#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QImage>
#include <QPainter>
#include <QJsonArray>
#include <QQmlApplicationEngine>
#include <QSignalSpy>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "assistant.h"
#include "backend.h"
#include "chartview.h"
#include "drawings.h"
#include "feed.h"
#include "indicators.h"
#include "schemes.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
// Every chart in the window, however deep.
QList<ChartView *> charts(QQuickItem *from) {
    QList<ChartView *> found;
    for (auto *child : from->childItems()) {
        if (auto *chart = qobject_cast<ChartView *>(child))
            found << chart;
        found << charts(child);
    }
    return found;
}

QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

Bars sampleBars(int count = 300) {
    Bars bars;
    double price = 100;
    for (int i = 0; i < count; ++i) {
        Bar b;
        b.time = 1'700'000'000 + qint64(i) * 3600;
        b.open = price;
        price += std::sin(i / 7.0) * 2 + std::cos(i / 3.0);
        b.close = price;
        b.high = std::max(b.open, b.close) + 1 + (i % 5) * 0.3;
        b.low = std::min(b.open, b.close) - 1 - (i % 3) * 0.2;
        b.volume = 10 + (i % 11) * 3;
        bars << b;
    }
    return bars;
}

} // namespace

class OspreyTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void movingAveragesMatchByHand() {
        const Line s{1, 2, 3, 4, 5, 6};
        const Line sma = ind::sma(s, 3);
        QVERIFY(std::isnan(sma[1]));
        QCOMPARE(sma[2], 2.0);
        QCOMPARE(sma[5], 5.0);
        // EMA seeds with the SMA of its first n values, then weights 2/(n+1).
        const Line ema = ind::ema(s, 3);
        QCOMPARE(ema[2], 2.0);
        QCOMPARE(ema[3], 3.0);
        const Line wma = ind::wma(s, 3);
        QCOMPARE(wma[2], (1 * 1 + 2 * 2 + 3 * 3) / 6.0);
        QCOMPARE(ind::highest(s, 2)[3], 4.0);
        QCOMPARE(ind::lowest(s, 2)[3], 3.0);
    }

    void rsiStaysInRangeAndKnowsExtremes() {
        Bars up;
        for (int i = 0; i < 40; ++i)
            up << Bar{i * 60, 1.0 + i, 1.5 + i, 0.5 + i, 1.0 + i, 1};
        const auto rsi = ind::compute("rsi", up, {14});
        QCOMPARE(rsi.lines.first().last(), 100.0);
        const auto mixed = ind::compute("rsi", sampleBars(), {14});
        for (double v : mixed.lines.first())
            QVERIFY(std::isnan(v) || (v >= 0 && v <= 100));
    }

    void everyIndicatorComputes() {
        // Each one returns a line per output, a value per bar, and some
        // values once there is enough history.
        const Bars bars = sampleBars(400);
        QVERIFY(ind::all().size() >= 50);
        QSet<QString> ids;
        for (const ind::Def &def : ind::all()) {
            QVERIFY2(!ids.contains(def.id), qPrintable("duplicate id " + def.id));
            ids << def.id;
            const ind::Result r = ind::compute(def.id, bars, {}, {60});
            QCOMPARE(r.lines.size(), def.outputs.size());
            QCOMPARE(r.shifts.size(), r.lines.size());
            bool any = false;
            for (const Line &line : r.lines) {
                QCOMPARE(line.size(), bars.size());
                for (double v : line) {
                    QVERIFY2(!std::isinf(v), qPrintable(def.id + " gave infinity"));
                    any = any || valid(v);
                }
            }
            QVERIFY2(any, qPrintable(def.id + " gave no values"));
            // Nothing breaks on a market with only a few candles.
            ind::compute(def.id, bars.mid(0, 3), {}, {60});
            ind::compute(def.id, Bars(), {}, {60});
        }
    }

    void bollingerBandsWrapTheBasis() {
        const auto bb = ind::compute("bb", sampleBars(), {20, 2});
        for (qsizetype i = 30; i < 300; ++i) {
            QVERIFY(bb.lines[0][i] >= bb.lines[1][i]);
            QVERIFY(bb.lines[2][i] <= bb.lines[1][i]);
        }
    }

    void heikinAshiAveragesTheCandle() {
        const Bars bars{{0, 10, 14, 8, 12, 1}, {60, 12, 15, 11, 13, 1}};
        const Bars ha = ind::heikinAshi(bars);
        QCOMPARE(ha[0].close, (10 + 14 + 8 + 12) / 4.0);
        QCOMPARE(ha[1].open, (ha[0].open + ha[0].close) / 2);
        QVERIFY(ha[1].high >= ha[1].open && ha[1].high >= ha[1].close);
    }

    void parsesKrakenHistory() {
        const QByteArray body = R"({"error":[],"result":{"XXBTZUSD":[
            [1794391200,"73700.0","74057.7","73594.4","73976.8","73931.4","101.65282872",5733],
            [1794394800,"73973.9","74043.1","73859.1","73920.6","73966.5","46.47212000",4728]],"last":1794394800}})";
        QString error;
        const Bars bars = MarketFeed::parseOhlc(body, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(bars.size(), 2);
        QCOMPARE(bars[0].time, 1794391200);
        QCOMPARE(bars[0].high, 74057.7);
        QCOMPARE(bars[1].volume, 46.47212);

        MarketFeed::parseOhlc(R"({"error":["EQuery:Unknown asset pair"]})", &error);
        QCOMPARE(error, QString("EQuery:Unknown asset pair"));
    }

    void liveCandlesMergeIntoTheSeries() {
        MarketFeed feed(nullptr, false);
        Series *s = feed.acquire("BTC/USD", 1);
        s->bars = {{1794331200, 1, 2, 0.5, 1.5, 3}}; // 2026-11-10 17:20 UTC
        QSignalSpy changed(s, &Series::changed);
        // The forming candle is replaced; the next one is appended.
        feed.handleSocketMessage(R"({"channel":"ohlc","type":"update","data":[{"symbol":"BTC/USD","open":1,"high":2.5,
            "low":0.5,"close":2.4,"trades":4,"volume":5,"vwap":1.8,"interval_begin":"2026-11-10T17:20:00.000000000Z",
            "interval":1,"timestamp":"2026-11-10T17:20:30.000000Z"}]})");
        QCOMPARE(s->bars.size(), 1);
        QCOMPARE(s->bars[0].close, 2.4);
        feed.handleSocketMessage(R"({"channel":"ohlc","type":"update","data":[{"symbol":"BTC/USD","open":2.4,"high":2.6,
            "low":2.3,"close":2.5,"volume":1,"interval_begin":"2026-11-10T17:21:00.000000000Z","interval":1}]})");
        QCOMPARE(s->bars.size(), 2);
        QCOMPARE(s->bars[1].time, s->bars[0].time + 60);
        QCOMPARE(changed.count(), 2);
        // Another timeframe of the same market is a different series.
        feed.handleSocketMessage(R"({"channel":"ohlc","data":[{"symbol":"BTC/USD","interval":5,"open":9,"high":9,
            "low":9,"close":9,"volume":1,"interval_begin":"2026-11-10T17:25:00.000000000Z"}]})");
        QCOMPARE(s->bars.size(), 2);
        feed.release(s);
    }

    void listsMarketsBusiestFirst() {
        MarketFeed feed(nullptr, false);
        feed.handlePairs(R"({"error":[],"result":{
            "XXBTZUSD":{"altname":"XBTUSD","wsname":"XBT/USD","pair_decimals":1,"status":"online"},
            "XDGUSD":{"altname":"XDGUSD","wsname":"XDG/USD","pair_decimals":7,"status":"online"},
            "OLDUSD":{"altname":"OLDUSD","wsname":"OLD/USD","pair_decimals":2,"status":"delisted"}}})");
        feed.handleTickers(R"({"error":[],"result":{
            "XXBTZUSD":{"c":["50000.0","1"],"o":"49000.0","v":["10","100"]},
            "XDGUSD":{"c":["0.1","1"],"o":"0.1","v":["5","1000"]}}})");
        const QVariantList markets = feed.markets();
        QCOMPARE(markets.size(), 2);
        QCOMPARE(markets[0].toMap().value("symbol").toString(), QString("BTC/USD"));
        QCOMPARE(markets[1].toMap().value("symbol").toString(), QString("DOGE/USD"));
        QCOMPARE(feed.decimals("DOGE/USD"), 7);
        QVERIFY(qAbs(markets[0].toMap().value("change").toDouble() - 100.0 / 49) < 1e-9);
    }

    void desksSaveAndComeBack() {
        QTemporaryDir dir;
        const QString path = dir.filePath("osprey/desks.json");
        {
            Backend backend(path);
            QCOMPARE(backend.desks().size(), Backend::defaultDesks().size());
            QVariantList desks = backend.desks();
            QVariantMap first = desks[0].toMap();
            first["name"] = "Mine";
            desks[0] = first;
            backend.save(desks, {{"scheme", "Nord"}});
            QVERIFY(backend.flush());
        }
        Backend again(path);
        QCOMPARE(again.desks()[0].toMap().value("name").toString(), QString("Mine"));
        QCOMPARE(again.settings().value("scheme").toString(), QString("Nord"));
        QVERIFY(again.catalog().size() == ind::all().size());
    }

    void schemesSwitchAndFollowTheTheme() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        Schemes schemes(&theme);
        QCOMPARE(schemes.current(), QString("Omarchy"));
        QVERIFY(schemes.names().size() >= 25);
        QSignalSpy changed(&schemes, &Schemes::changed);
        schemes.setCurrent("Nord");
        QCOMPARE(changed.count(), 1);
        QCOMPARE(schemes.scheme().bg, QColor("#2e3440"));
        schemes.setCurrent("No such scheme");
        QCOMPARE(schemes.current(), QString("Nord"));
        for (const Scheme &s : Schemes::builtIn())
            QCOMPARE(s.palette.size(), 8);
    }

    void chartPaintsCandles() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        Schemes schemes(&theme);
        schemes.setCurrent("Midnight");
        MarketFeed feed(nullptr, false);
        ChartView chart;
        chart.setSize(QSizeF(800, 500));
        chart.setIndicators({QVariantMap{{"id", "bb"}}, QVariantMap{{"id", "rsi"}}, QVariantMap{{"id", "macd"}}});
        chart.setBarsForTest(sampleBars());
        QImage image(800, 500, QImage::Format_ARGB32);
        QPainter painter(&image);
        chart.paint(&painter);
        painter.end();
        // Both candle colors are on it.
        bool up = false, down = false;
        for (int y = 0; y < image.height(); y += 2)
            for (int x = 0; x < 700; x += 2) {
                const QColor c = image.pixelColor(x, y);
                up = up || c == schemes.scheme().up;
                down = down || c == schemes.scheme().down;
            }
        QVERIFY(up);
        QVERIFY(down);
        QVERIFY(!std::isnan(chart.lastPrice()));

        for (const char *type : {"hollow", "heikin", "bars", "line", "area"}) {
            chart.setChartType(type);
            QPainter again(&image);
            chart.paint(&again);
        }
    }

    void chartDescribesItselfForClaude() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        Schemes schemes(&theme);
        Drawings drawings(dir.filePath("drawings.json"));
        ChartView chart;
        chart.setLive(false);
        chart.setSize(QSizeF(800, 500));
        chart.setInterval(15);
        chart.setIndicators({QVariantMap{{"id", "rsi"}, {"params", QVariantList{14}}}, QVariantMap{{"id", "macd"}}});
        const Bars bars = sampleBars();
        chart.setBarsForTest(bars);
        chart.setSymbol("TST/USD");
        Drawing line;
        line.type = "hline";
        line.p1 = 123.5;
        drawings.add("TST/USD", line);
        QImage image(800, 500, QImage::Format_ARGB32);
        QPainter painter(&image);
        chart.paint(&painter);
        painter.end();

        const QString text = chart.describe(10, true);
        QVERIFY2(text.startsWith("<chart market=\"TST/USD\" timeframe=\"15m\""), qPrintable(text));
        QVERIFY(text.contains("selected=\"yes\""));
        QVERIFY(text.contains("RSI 14 ("));
        QVERIFY(text.contains("guide lines at 70, 50, 30"));
        QVERIFY(text.contains("horizontal line at"));
        // A header, then the newest ten candles, the last one the newest bar,
        // each with a value per indicator output.
        const QStringList rows = text.section("oldest first):\n", 1).section("</chart>", 0, 0).trimmed().split('\n');
        QCOMPARE(rows.size(), 11);
        QVERIFY2(rows[0].startsWith("time,open,high,low,close,volume,RSI 14,MACD"), qPrintable(rows[0]));
        const int columns = rows[0].split(',').size();
        QCOMPARE(columns, 6 + 1 + 3);
        for (int i = 1; i < rows.size(); ++i)
            QCOMPARE(rows[i].split(',').size(), columns);
        QVERIFY(rows.last().contains(QString::number(bars.last().close, 'f', chart.decimals())));
        const double rsi = rows.last().split(',')[6].toDouble();
        QVERIFY(rsi > 0 && rsi < 100);
        QVERIFY(chart.describe(40, false).contains("selected=\"no\""));
    }

    void claudeConversationStreamsAndReplays() {
        // A stand-in for `claude -p`: it answers each JSON line with a streamed
        // "Answer N" and a result, and logs what it was sent.
        QTemporaryDir dir;
        const QString fake = dir.filePath("claude");
        QVERIFY(write(fake, QByteArray(
            "#!/bin/bash\n"
            "n=0\n"
            "while IFS= read -r line; do\n"
            "  n=$((n+1))\n"
            "  printf '%s\\n' \"$line\" >> \"$(dirname \"$0\")/sent\"\n"
            "  echo '{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"Answer \"}}}'\n"
            "  echo '{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"'$n'\"}}}'\n"
            "  echo '{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"Answer '$n'\"}'\n"
            "done\n")));
        QFile::setPermissions(fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Assistant claude;
        claude.setProgram(fake);
        claude.setWorkDir(dir.filePath("work"));
        QSignalSpy done(&claude, &Assistant::finished);
        QString streamed;
        connect(&claude, &Assistant::delta, this, [&](const QString &t) { streamed += t; });

        claude.ask("What is RSI?", "<chart market=\"TST/USD\">rows</chart>");
        QVERIFY(claude.busy());
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(streamed, QString("Answer 1"));
        QVERIFY(!claude.busy());
        QFile sentFile(dir.filePath("sent"));
        QVERIFY(sentFile.open(QIODevice::ReadOnly));
        const QString sent = QString::fromUtf8(sentFile.readAll());
        QVERIFY2(sent.contains("<charts>\\n<chart market=\\\"TST/USD\\\">rows</chart>\\n</charts>\\n\\nWhat is RSI?"),
                 qPrintable(sent));

        // After the process stops (idle), the next question replays the first.
        claude.setIdleLimit(10);
        claude.ask("And now?", "");
        QTRY_COMPARE(done.size(), 2);
        QTRY_VERIFY(!claude.running());
        claude.ask("Third?", "");
        QTRY_COMPARE(done.size(), 3);
        QFile f(dir.filePath("sent"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString last = QString::fromUtf8(f.readAll()).trimmed().section('\n', -1);
        QVERIFY2(last.contains("**Me:** What is RSI?") && last.contains("**You:** Answer 2"), qPrintable(last));
        QCOMPARE(claude.turns().size(), 3);

        // A missing program says so instead of hanging.
        Assistant none;
        none.setProgram(dir.filePath("nothing-here"));
        QSignalSpy failed(&none, &Assistant::failed);
        none.ask("Hello?", "");
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(!none.busy());
        QVERIFY(none.turns().isEmpty());
    }

    void drawingsAreDrawnMovedAndRemoved() {
        QTemporaryDir dir;
        const QString path = dir.filePath("drawings.json");
        Drawings drawings(path);
        ChartView chart;
        chart.setLive(false);
        chart.setSize(QSizeF(800, 500));
        const Bars bars = sampleBars();
        chart.setBarsForTest(bars);
        chart.setSymbol("TST/USD");
        QImage image(800, 500, QImage::Format_ARGB32);
        auto paint = [&] {
            QPainter painter(&image);
            chart.paint(&painter);
        };
        paint();
        const QImage before = image.copy();
        auto list = [&] { return drawings.on("TST/USD"); };
        auto near = [](QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()) < 1.5; };

        // A trend line, dragged out: its ends are where the drag began and ended.
        const QPointF a(300, 200), b(500, 260);
        chart.setTool("trend");
        chart.dragForTest(a, b);
        QCOMPARE(list().size(), 1);
        QCOMPARE(list()[0].type, QString("trend"));
        QVERIFY(near(chart.pointForTest(list()[0].t1, list()[0].p1), a));
        QVERIFY(near(chart.pointForTest(list()[0].t2, list()[0].p2), b));
        // The tool is used up, and the new line is selected.
        QCOMPARE(chart.tool(), QString());
        QVERIFY(chart.hasSelection());

        // A ray by two clicks; Esc between them leaves nothing.
        chart.setTool("ray");
        chart.clickForTest(QPointF(100, 300));
        QVERIFY(chart.cancelDrawing());
        QCOMPARE(list().size(), 1);
        QCOMPARE(chart.tool(), QString("ray"));
        chart.clickForTest(QPointF(100, 300));
        chart.clickForTest(QPointF(200, 280));
        QCOMPARE(list().size(), 2);
        QCOMPARE(list()[1].type, QString("ray"));

        // A horizontal line takes one click and keeps that price.
        chart.setTool("hline");
        chart.clickForTest(QPointF(400, 150));
        QCOMPARE(list().size(), 3);
        QVERIFY(std::abs(chart.pointForTest(list()[2].t1, list()[2].p1).y() - 150) < 1.5);
        for (const char *type : {"vline", "rect", "fib"}) {
            chart.setTool(type);
            chart.dragForTest(QPointF(150, 120), QPointF(260, 220));
        }
        QCOMPARE(list().size(), 6);
        paint();

        // The trend line changes the picture along its middle.
        bool inked = false;
        const QPointF mid = (a + b) / 2;
        for (int dy = -2; dy <= 2 && !inked; ++dy)
            inked = image.pixelColor(int(mid.x()), int(mid.y()) + dy) != before.pixelColor(int(mid.x()), int(mid.y()) + dy);
        QVERIFY(inked);

        // Dragging the trend line's body moves both ends by the same amount.
        const int trendId = list()[0].id;
        chart.dragForTest(mid, mid + QPointF(0, 40));
        const Drawing *moved = drawings.find("TST/USD", trendId);
        QVERIFY(moved);
        QVERIFY(near(chart.pointForTest(moved->t1, moved->p1), a + QPointF(0, 40)));
        QVERIFY(near(chart.pointForTest(moved->t2, moved->p2), b + QPointF(0, 40)));
        // Dragging an end moves just that end.
        chart.dragForTest(b + QPointF(0, 40), QPointF(560, 330));
        moved = drawings.find("TST/USD", trendId);
        QVERIFY(near(chart.pointForTest(moved->t1, moved->p1), a + QPointF(0, 40)));
        QVERIFY(near(chart.pointForTest(moved->t2, moved->p2), QPointF(560, 330)));

        // Delete removes the selected one; a right-click removes the one under it.
        QVERIFY(chart.hasSelection());
        QVERIFY(chart.deleteSelected());
        QCOMPARE(list().size(), 5);
        QVERIFY(!drawings.find("TST/USD", trendId));
        chart.clickForTest(QPointF(600, 150), true);
        QCOMPARE(list().size(), 4);
        // A right-click on empty chart removes nothing.
        chart.clickForTest(QPointF(700, 420), true);
        QCOMPARE(list().size(), 4);

        // An empty-chart click still scrolls rather than drawing.
        chart.dragForTest(QPointF(700, 400), QPointF(650, 400));
        QCOMPARE(list().size(), 4);

        // Saved, and they come back.
        QVERIFY(drawings.flush());
        Drawings again(path);
        QCOMPARE(again.count("TST/USD"), 4);
        QCOMPARE(again.on("TST/USD")[0].type, QString("ray"));
        again.clear("TST/USD");
        QCOMPARE(again.count("TST/USD"), 0);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language, theme and desks file, and no network, so the test
        // never depends on the desktop or on Kraken.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("desks.json"));
        Schemes schemes(&theme);
        MarketFeed feed(nullptr, false);
        qmlRegisterType<ChartView>("Osprey", 1, 0, "ChartView");
        // Made before the engine, so it outlives the window that uses it.
        Assistant claude;
        claude.setProgram(dir.filePath("no-claude"));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("schemes", &schemes);
        engine.rootContext()->setContextProperty("feed", &feed);
        engine.rootContext()->setContextProperty("claude", &claude);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // The first desk shows its four charts.
        auto shown = [&] {
            const QList<ChartView *> all = charts(window->contentItem());
            return std::count_if(all.begin(), all.end(), [](ChartView *c) { return c->isVisible(); });
        };
        // The desks behind the first are made, but hidden.
        QTRY_COMPARE(shown(), 4);
        QCOMPARE(window->property("current").toInt(), 0);

        // A new desk, then undo takes it away again.
        const int desks = window->property("desks").toList().size();
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier);
        QTRY_COMPARE(window->property("desks").toList().size(), desks + 1);
        QCOMPARE(window->property("current").toInt(), desks);
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(window->property("desks").toList().size(), desks);

        // The layout changes from the keyboard and is saved with the desk.
        auto desk = [&] {
            return window->property("desks").toList()[window->property("current").toInt()].toMap();
        };
        const QString before = desk().value("layout").toString();
        QTest::keyClick(window, Qt::Key_L);
        QVERIFY(desk().value("layout").toString() != before);

        // A timeframe key changes the focused chart.
        QTest::keyClick(window, Qt::Key_2);
        QTRY_COMPARE(desk().value("charts").toList()[0].toMap().value("interval").toInt(), 5);

        // The window title follows the focused chart.
        auto titleFor = [&](int i) {
            const QVariantMap chart = desk().value("charts").toList()[i].toMap();
            return "Osprey — " + chart.value("symbol").toString() + " · " + feed.intervalLabel(chart.value("interval").toInt());
        };
        QTRY_COMPARE(window->title(), titleFor(0));
        QTest::keyClick(window, Qt::Key_3);
        QVERIFY(titleFor(0) != titleFor(1));
        QTest::keyClick(window, Qt::Key_Tab);
        QTRY_COMPARE(window->title(), titleFor(1));
        QTest::keyClick(window, Qt::Key_Tab, Qt::ShiftModifier);
        QTRY_COMPARE(window->title(), titleFor(0));
        QTest::keyClick(window, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(window->title(), titleFor(0));
        QTest::keyClick(window, Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);

        // A new market shows in the chart's header and in the title.
        QVariant focused;
        QMetaObject::invokeMethod(window, "focusedCell", Q_RETURN_ARG(QVariant, focused));
        auto *cell = focused.value<QObject *>();
        QVERIFY(cell);
        QMetaObject::invokeMethod(cell, "setSymbol", Q_ARG(QVariant, QString("LTC/ETH")));
        auto headerShows = [&](const QString &text) {
            for (auto *child : cell->findChildren<QObject *>())
                if (child->property("text").toString() == text)
                    return true;
            return false;
        };
        QTRY_VERIFY(headerShows("LTC/ETH  ▾"));
        QTRY_VERIFY(window->title().startsWith("Osprey — LTC/ETH · "));

        // The first data puts the price and change in the title; a trade
        // after that waits for the next minute's tick.
        auto *chart = cell->property("chart").value<ChartView *>();
        QVERIFY(chart);
        Bars bars = sampleBars();
        chart->setBarsForTest(bars);
        const QString priced = window->title();
        QVERIFY2(priced.contains("  " + chart->formatPrice(bars.last().close) + "  "), qPrintable(priced));
        QVERIFY(priced.endsWith("%"));
        bars.last().close *= 1.5;
        chart->setBarsForTest(bars);
        QCOMPARE(window->title(), priced);
        // The tick comes by itself (shortened here from a minute).
        window->setProperty("titleEvery", 200);
        QMetaObject::invokeMethod(window->findChild<QObject *>("titleTimer"), "restart");
        QTRY_VERIFY_WITH_TIMEOUT(window->title().contains("  " + chart->formatPrice(bars.last().close) + "  "), 2000);

        // The colors cycle.
        const QString scheme = schemes.current();
        QTest::keyClick(window, Qt::Key_S);
        QVERIFY(schemes.current() != scheme);

        // Every dialog opens and closes.
        for (const auto &[key, name] : {std::pair{Qt::Key_M, "marketSearch"}}) {
            QTest::keyClick(window, key);
            QTRY_VERIFY(window->activeFocusItem() && window->activeFocusItem()->objectName() == name);
            // Typed letters go to the search, not to the shortcuts.
            for (char c : QByteArray("eth"))
                QTest::keyClick(window, c);
            QCOMPARE(window->activeFocusItem()->property("text").toString(), QString("eth"));
            QTest::keyClick(window, Qt::Key_Escape);
            auto *picker = window->findChild<QObject *>("picker");
            QTRY_VERIFY(picker && !picker->property("visible").toBool());
        }
        // A opens Claude's window beside the charts with the question box
        // ready; typed letters go to it, not to the shortcuts, and the chart
        // that was selected stays selected.
        const int focusBefore = window->property("activeDesk").value<QObject *>()->property("focusIndex").toInt();
        const QString layoutBefore = desk().value("layout").toString();
        QTest::keyClick(window, Qt::Key_A);
        QTRY_VERIFY(window->property("claudeOpen").toBool());
        QTRY_VERIFY(window->activeFocusItem() && window->activeFocusItem()->objectName() == "claudeInput");
        auto *claudeCell = item(window->contentItem(), "claudeCell");  // made on the desk on screen only
        QVERIFY(claudeCell && claudeCell->isVisible());
        QVERIFY(claudeCell->width() >= 300);
        for (char c : QByteArray("ml"))
            QTest::keyClick(window, c);
        QCOMPARE(window->activeFocusItem()->property("text").toString(), QString("ml"));
        QCOMPARE(desk().value("layout").toString(), layoutBefore);
        QCOMPARE(window->property("activeDesk").value<QObject *>()->property("focusIndex").toInt(), focusBefore);
        // Asking with no Claude Code installed says so in the window.
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!window->property("claudeError").toString().isEmpty());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->property("claudeTyping").toBool());
        // The charts get the keys back; the button closes Claude again.
        QMetaObject::invokeMethod(window, "setClaudeOpen", Q_ARG(QVariant, false));
        QTRY_VERIFY(!claudeCell->isVisible());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(OspreyTests)
#include "osprey_tests.moc"
