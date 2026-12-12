#include "chartview.h"

#include <QDateTime>
#include <QFontMetricsF>
#include <QLocale>
#include <QPainter>
#include <QCursor>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "schemes.h"

namespace {

constexpr double kRightMargin = 6; // empty bars right of the newest one

double niceStep(double raw) {
    if (!(raw > 0))
        return 1;
    const double mag = std::pow(10, std::floor(std::log10(raw)));
    const double f = raw / mag;
    return (f <= 1 ? 1 : f <= 2 ? 2 : f <= 2.5 ? 2.5 : f <= 5 ? 5 : 10) * mag;
}

QColor alpha(QColor c, double a) {
    c.setAlphaF(a);
    return c;
}

} // namespace

double ChartView::Pane::y(double v) const {
    if (log)
        v = v > 0 ? std::log(v) : min;
    if (max <= min)
        return rect.center().y();
    return rect.bottom() - (v - min) / (max - min) * rect.height();
}

double ChartView::Pane::value(double yy) const {
    const double v = min + (rect.bottom() - yy) / rect.height() * (max - min);
    return log ? std::exp(v) : v;
}

ChartView::ChartView(QQuickItem *parent) : QQuickPaintedItem(parent) {
    // Right-clicks are taken only on a drawing (to remove it).
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setOpaquePainting(true);
    setAntialiasing(true);
    m_throttle.setSingleShot(true);
    // Busy markets update many times a second; a chart redraws at most four.
    m_throttle.setInterval(250);
    connect(&m_throttle, &QTimer::timeout, this, &ChartView::recompute);
    m_clock.setInterval(1000);
    connect(&m_clock, &QTimer::timeout, this, &ChartView::tick);
    connect(Schemes::instance(), &Schemes::changed, this, [this] {
        rebuildIndicators();
        update();
    });
    connect(Drawings::instance(), &Drawings::changed, this, [this](const QString &symbol) {
        if (symbol != m_symbol)
            return;
        if (m_selected && !Drawings::instance()->find(m_symbol, m_selected))
            select(0);
        update();
    });
}

ChartView::~ChartView() { detach(); }

void ChartView::setSymbol(const QString &symbol) {
    if (symbol == m_symbol)
        return;
    detach();
    m_symbol = symbol;
    m_placing = 0;
    select(0);
    m_autoScale = true;
    m_scroll = 0;
    attach();
    emit symbolChanged();
}

void ChartView::setInterval(int interval) {
    if (interval == m_interval || interval <= 0)
        return;
    detach();
    m_interval = interval;
    m_scroll = 0;
    m_autoScale = true;
    attach();
    emit intervalChanged();
}

void ChartView::setChartType(const QString &type) {
    if (type == m_chartType)
        return;
    m_chartType = type;
    recompute();
    emit chartTypeChanged();
}

void ChartView::setIndicators(const QVariantList &list) {
    m_indicators = list;
    rebuildIndicators();
    update();
    emit indicatorsChanged();
}

void ChartView::setLogScale(bool on) {
    if (on == m_log)
        return;
    m_log = on;
    m_autoScale = true;
    update();
    emit optionsChanged();
}

void ChartView::setShowVolume(bool on) {
    if (on == m_volume)
        return;
    m_volume = on;
    update();
    emit optionsChanged();
}

void ChartView::setShowGrid(bool on) {
    if (on == m_grid)
        return;
    m_grid = on;
    update();
    emit optionsChanged();
}

void ChartView::setShowCountdown(bool on) {
    if (on == m_countdown)
        return;
    m_countdown = on;
    if (on && m_series)
        m_clock.start();
    else
        m_clock.stop();
    update();
    emit optionsChanged();
}

void ChartView::setFontSize(int size) {
    size = std::clamp(size, 8, 20);
    if (size == m_fontSize)
        return;
    m_fontSize = size;
    update();
    emit optionsChanged();
}

void ChartView::setLive(bool on) {
    if (on == m_live)
        return;
    m_live = on;
    if (on)
        attach();
    else
        detach();
    emit liveChanged();
}

void ChartView::itemChange(ItemChange change, const ItemChangeData &value) {
    // Only a chart on screen holds a feed: the desks behind the current one
    // cost nothing.
    if (change == ItemVisibleHasChanged) {
        if (value.boolValue)
            attach();
        else
            detach();
    }
    QQuickPaintedItem::itemChange(change, value);
}

void ChartView::tick() {
    QString text;
    const Bars &bars = m_series ? m_series->bars : m_testBars;
    if (m_countdown && m_series && !bars.isEmpty() && m_countdownPos.x() >= 0) {
        const qint64 left = bars.last().time + qint64(m_interval) * 60 - QDateTime::currentSecsSinceEpoch();
        if (left > 0 && left <= qint64(m_interval) * 60) {
            const qint64 hh = left / 3600, mm = (left % 3600) / 60, ss = left % 60;
            text = hh >= 24  ? QString("%1d %2h").arg(hh / 24).arg(hh % 24)
                   : hh > 0 ? QString("%1:%2:%3").arg(hh).arg(mm, 2, 10, QChar('0')).arg(ss, 2, 10, QChar('0'))
                            : QString("%1:%2").arg(mm, 2, 10, QChar('0')).arg(ss, 2, 10, QChar('0'));
        }
    }
    if (text != m_countdownText) {
        m_countdownText = text;
        emit countdownChanged();
    }
}

void ChartView::attach() {
    if (m_series || m_symbol.isEmpty() || !m_live || !isVisible() || !m_testBars.isEmpty())
        return;
    m_series = MarketFeed::instance()->acquire(m_symbol, m_interval);
    connect(m_series, &Series::changed, this, &ChartView::seriesChanged);
    m_lastCount = m_series->bars.size();
    if (m_countdown)
        m_clock.start();
    recompute();
}

void ChartView::detach() {
    m_clock.stop();
    if (!m_series)
        return;
    disconnect(m_series, nullptr, this, nullptr);
    if (auto *feed = MarketFeed::existing())
        feed->release(m_series);
    m_series = nullptr;
    m_shown.clear();
    m_computed.clear();
}

void ChartView::setBarsForTest(const Bars &bars) {
    detach();
    m_testBars = bars;
    m_lastCount = bars.size();
    recompute();
}

void ChartView::seriesChanged() {
    const qsizetype count = m_series ? m_series->bars.size() : 0;
    // Scrolled back into history, the view stays on the same candles as new
    // ones arrive; at the right edge it follows them.
    if (m_scroll > 0.5 && count > m_lastCount && m_lastCount > 0)
        m_scroll += count - m_lastCount;
    m_lastCount = count;
    if (m_shown.isEmpty())
        recompute();
    else if (!m_throttle.isActive())
        m_throttle.start();
}

void ChartView::recompute() {
    const Bars &bars = m_series ? m_series->bars : m_testBars;
    m_shown = m_chartType == "heikin" ? ind::heikinAshi(bars) : bars;
    rebuildIndicators();
    update();
    emit dataChanged();
}

void ChartView::rebuildIndicators() {
    const Bars &bars = m_series ? m_series->bars : m_testBars;
    const Scheme &scheme = Schemes::instance()->scheme();
    m_computed.clear();
    // A second EMA takes other colors than the first.
    QHash<QString, int> seen;
    for (const QVariant &v : std::as_const(m_indicators)) {
        const QVariantMap m = v.toMap();
        Computed c;
        c.def = ind::find(m.value("id").toString());
        if (!c.def)
            continue;
        for (const QVariant &p : m.value("params").toList())
            c.params << p.toDouble();
        for (qsizetype i = c.params.size(); i < c.def->params.size(); ++i)
            c.params << c.def->params[i].value;
        c.hidden = m.value("hidden").toBool();
        const QVariantList colors = m.value("colors").toList();
        const int repeat = seen[c.def->id]++;
        for (qsizetype i = 0; i < c.def->outputs.size(); ++i) {
            const QColor picked(i < colors.size() ? colors[i].toString() : QString());
            const int slot = c.def->outputs[i].slot;
            c.colors << (picked.isValid() ? picked : scheme.slot(slot >= 0 ? slot + repeat * 3 : slot));
        }
        if (!c.hidden)
            c.result = ind::compute(c.def->id, bars, c.params, {m_interval});
        m_computed << c;
    }
}

double ChartView::lastPrice() const { return m_shown.isEmpty() ? NaN : (m_series ? m_series->bars : m_testBars).last().close; }

double ChartView::change() const {
    const Bars &bars = m_series ? m_series->bars : m_testBars;
    if (bars.isEmpty())
        return NaN;
    // The change over the last day, or over the newest candle when candles
    // are a day or longer.
    const qint64 since = bars.last().time + qint64(m_interval) * 60 - 86400;
    double from = bars.last().open;
    if (m_interval < 1440)
        for (qsizetype i = bars.size() - 1; i >= 0 && bars[i].time >= since; --i)
            from = bars[i].open;
    return from > 0 ? 100 * (bars.last().close - from) / from : NaN;
}

int ChartView::decimals() const {
    if (auto *feed = MarketFeed::existing(); feed && feed->decimals(m_symbol) >= 0)
        return feed->decimals(m_symbol);
    const double p = std::abs(lastPrice());
    if (!valid(p))
        return 2;
    return p >= 1000 ? 1 : p >= 10 ? 2 : p >= 1 ? 4 : p >= 0.01 ? 5 : 8;
}

QString ChartView::formatPrice(double value) const {
    if (!valid(value))
        return QStringLiteral("—");
    return QLocale().toString(value, 'f', decimals());
}

QString ChartView::formatValue(double v) const {
    if (!valid(v))
        return QStringLiteral("—");
    const double a = std::abs(v);
    const QLocale locale;
    if (a >= 1e9)
        return locale.toString(v / 1e9, 'f', 2) + "B";
    if (a >= 1e6)
        return locale.toString(v / 1e6, 'f', 2) + "M";
    if (a >= 1e4)
        return locale.toString(v / 1e3, 'f', 1) + "K";
    if (a >= 100)
        return locale.toString(v, 'f', 1);
    if (a >= 1 || a == 0)
        return locale.toString(v, 'f', 2);
    return locale.toString(v, 'g', 3);
}

QString ChartView::describe(int maxBars, bool selected) const {
    const Bars &raw = m_series ? m_series->bars : m_testBars;
    auto attr = [](QString s) { return s.replace('&', "&amp;").replace('"', "&quot;").replace('<', "&lt;"); };
    QString out = QString("<chart market=\"%1\" timeframe=\"%2\" type=\"%3\" scale=\"%4\" selected=\"%5\">\n")
                      .arg(attr(m_symbol), MarketFeed::label(m_interval), m_chartType, m_log ? "log" : "linear",
                           selected ? "yes" : "no");
    const int n = m_shown.size();
    if (n == 0 || raw.isEmpty()) {
        out += (m_series && !m_series->error.isEmpty() ? "No data: " + m_series->error : QString("No data yet.")) + '\n';
        return out + "</chart>\n";
    }
    const int dp = decimals();
    auto price = [dp](double v) { return valid(v) ? QString::number(v, 'f', dp) : QString(); };
    auto value = [](double v) { return valid(v) ? QString::number(v, 'g', 6) : QString(); };
    auto when = [](qint64 t) { return QDateTime::fromSecsSinceEpoch(t).toString("yyyy-MM-dd HH:mm"); };

    // The candles on screen, as paint() works them out; before the first
    // paint, the newest ones.
    const double right = rightIndex();
    const double perBar = m_barSpace > 0 ? m_barSpace : 8;
    const double left = right - (m_plotWidth > 10 ? m_plotWidth : 800) / perBar;
    int to = std::clamp(int(std::floor(right)), 0, n - 1);
    int from = std::clamp(int(std::ceil(left)), 0, to);
    if (to - from + 1 > maxBars)
        from = to - std::max(1, maxBars) + 1;

    const double chg = change();
    out += QString("Last price %1").arg(price(raw.last().close));
    if (valid(chg))
        out += QString(", %1%2% over %3").arg(chg >= 0 ? "+" : "").arg(QString::number(chg, 'f', 2))
                   .arg(m_interval < 1440 ? "the last 24 hours" : "the newest candle");
    out += QString(". %1 candles loaded, from %2.\n").arg(raw.size()).arg(when(raw.first().time));
    if (m_chartType == "heikin")
        out += "The chart draws Heikin Ashi candles; the CSV has the real candles.\n";

    // One column per output of each indicator shown.
    QStringList header{"time", "open", "high", "low", "close", "volume"};
    struct Column { const Line *line; int shift; };
    QVector<Column> columns;
    QStringList listed, hiddenNames;
    for (const Computed &c : m_computed) {
        QStringList params;
        for (double p : c.params)
            params << QString::number(p, 'g', 6);
        const QString name = c.def->shortName + (params.isEmpty() ? QString() : ' ' + params.join(' '));
        if (c.hidden) {
            hiddenNames << name;
            continue;
        }
        QString line = name + " (" + c.def->name + (c.def->overlay ? ", on the price" : ", own pane");
        QStringList levels;
        for (double l : c.def->levels)
            levels << QString::number(l, 'g', 6);
        if (!levels.isEmpty())
            line += ", guide lines at " + levels.join(", ");
        listed << line + ")";
        for (qsizetype k = 0; k < c.def->outputs.size() && k < c.result.lines.size(); ++k) {
            header << (c.def->outputs.size() > 1 ? name + ' ' + c.def->outputs[k].name : name);
            columns.push_back({&c.result.lines[k], k < c.result.shifts.size() ? c.result.shifts[k] : 0});
        }
    }
    out += "Indicators: " + (listed.isEmpty() ? QString("none") : listed.join("; ")) + ".\n";
    if (!hiddenNames.isEmpty())
        out += "Hidden indicators (not computed): " + hiddenNames.join(", ") + ".\n";

    const QVector<Drawing> drawings = Drawings::instance() ? Drawings::instance()->on(m_symbol) : QVector<Drawing>();
    if (!drawings.isEmpty()) {
        QStringList ds;
        for (const Drawing &d : drawings) {
            if (d.type == "hline")
                ds << "horizontal line at " + price(d.p1);
            else if (d.type == "vline")
                ds << "vertical line at " + when(qint64(d.t1));
            else
                ds << QString("%1 from %2 @ %3 to %4 @ %5")
                          .arg(d.type == "trend" ? "trend line" : d.type == "rect" ? "rectangle"
                               : d.type == "fib" ? "Fibonacci retracement" : d.type)
                          .arg(when(qint64(d.t1)), price(d.p1), when(qint64(d.t2)), price(d.p2));
        }
        out += "Drawn by the person: " + ds.join("; ") + ".\n";
    }

    out += QString("Candles on screen (%1, oldest first):\n").arg(to - from + 1);
    out += header.join(',') + '\n';
    for (int i = from; i <= to && i < raw.size(); ++i) {
        const Bar &b = raw[i];
        QStringList row{when(b.time), price(b.open), price(b.high), price(b.low), price(b.close), value(b.volume)};
        for (const Column &col : columns) {
            const int j = i - col.shift;  // a line drawn ahead shows at i what it computed at i - shift
            row << (j >= 0 && j < col.line->size() ? value((*col.line)[j]) : QString());
        }
        out += row.join(',') + '\n';
    }
    return out + "</chart>\n";
}

QString ChartView::formatTime(qint64 t, bool full) const {
    const QDateTime d = QDateTime::fromSecsSinceEpoch(t);
    if (full)
        return m_interval >= 1440 ? d.toString("ddd d MMM yyyy") : d.toString("ddd d MMM yy  HH:mm");
    return d.toString("HH:mm");
}

void ChartView::resetView() {
    m_barSpace = 8;
    m_scroll = 0;
    m_autoScale = true;
    update();
}

void ChartView::zoom(double factor) {
    m_barSpace = std::clamp(m_barSpace * factor, 1.0, 64.0);
    update();
}

void ChartView::pan(double bars) {
    const double n = m_shown.size();
    m_scroll = std::clamp(m_scroll + bars, -std::max(10.0, m_plotWidth / m_barSpace / 2), std::max(0.0, n - 5));
    update();
}

double ChartView::rightIndex() const { return double(m_shown.size()) - 1 + kRightMargin - m_scroll; }

double ChartView::xFor(double index) const { return m_plotWidth - (rightIndex() - index) * m_barSpace - m_barSpace / 2; }

double ChartView::indexAt(double x) const { return rightIndex() - (m_plotWidth - x) / m_barSpace + 0.5; }

void ChartView::layoutPanes(QVector<Pane> &panes) const {
    const double timeH = m_fontSize + 12;
    const double avail = height() - timeH;
    int subs = 0;
    for (const Computed &c : m_computed)
        subs += !c.def->overlay && !c.hidden;
    double subH = 0;
    if (subs > 0) {
        subH = std::clamp(avail * (subs <= 2 ? 0.22 : 0.55 / subs), 36.0, 170.0);
        subH = std::min(subH, avail * 0.6 / subs);
    }
    panes.clear();
    Pane main;
    main.rect = QRectF(0, 0, m_plotWidth, avail - subs * subH);
    main.log = m_log;
    panes << main;
    for (int i = 0; i < subs; ++i) {
        Pane p;
        p.rect = QRectF(0, main.rect.bottom() + i * subH, m_plotWidth, subH);
        panes << p;
    }
}

void ChartView::paint(QPainter *p) {
    const Scheme &s = Schemes::instance()->scheme();
    const QRectF all(0, 0, width(), height());
    p->fillRect(all, s.bg);

    QFont font = p->font();
    font.setPixelSize(m_fontSize);
    p->setFont(font);
    const QFontMetricsF fm(font);
    const double timeH = m_fontSize + 12;

    const int n = m_shown.size();
    // The axis is as wide as the widest price it shows.
    const double sample = n ? std::max(std::abs(m_shown.last().high), std::abs(m_shown.first().high)) * 1.5 : 1000;
    m_axisWidth = std::max(56.0, fm.horizontalAdvance(formatPrice(sample)) + 18);
    m_plotWidth = std::max(10.0, width() - m_axisWidth);

    if (n == 0) {
        p->setPen(s.dim);
        QString text = m_series && !m_series->error.isEmpty() ? m_series->error
                       : m_symbol.isEmpty()                    ? tr("Pick a market")
                                                               : tr("Loading %1…").arg(m_symbol);
        p->drawText(all, Qt::AlignCenter, text);
        return;
    }

    QVector<Pane> panes;
    layoutPanes(panes);
    Pane &main = panes[0];
    m_mainRect = main.rect;

    const double right = rightIndex();
    const double left = right - m_plotWidth / m_barSpace;
    const int from = std::max(0, int(std::floor(left)) - 1);
    const int to = std::min(n - 1, int(std::ceil(right)) + 1);

    // The price range: fitted to what is on screen unless dragged by hand.
    if (m_autoScale) {
        double lo = std::numeric_limits<double>::max(), hi = -lo;
        for (int i = from; i <= to; ++i)
            lo = std::min(lo, m_shown[i].low), hi = std::max(hi, m_shown[i].high);
        for (const Computed &c : std::as_const(m_computed)) {
            if (!c.def->overlay || c.hidden)
                continue;
            for (qsizetype k = 0; k < c.result.lines.size(); ++k) {
                const Line &line = c.result.lines[k];
                const int shift = c.result.shifts.value(k);
                for (int i = std::max(0, from - shift); i <= std::min<int>(line.size() - 1, to - shift); ++i)
                    if (valid(line[i]))
                        lo = std::min(lo, line[i]), hi = std::max(hi, line[i]);
            }
        }
        if (lo > hi)
            lo = hi = m_shown.last().close;
        if (m_log && lo > 0)
            lo = std::log(lo), hi = std::log(hi);
        const double pad = std::max((hi - lo) * 0.08, std::abs(hi) * 1e-6);
        m_min = lo - pad;
        m_max = hi + pad;
        if (m_volume) // room below the candles for the volume columns
            m_min -= (hi - lo) * 0.12;
    }
    main.min = m_min, main.max = m_max;

    // Grid and price labels.
    auto drawAxisFor = [&](const Pane &pane, bool prices, const QVector<double> *levels = nullptr) {
        const double rangeLo = pane.log ? std::exp(pane.min) : pane.min;
        const double rangeHi = pane.log ? std::exp(pane.max) : pane.max;
        const double step = niceStep((rangeHi - rangeLo) / std::max(1.0, pane.rect.height() / (m_fontSize * (prices ? 4.2 : 2.6))));
        p->setPen(s.dim);
        QVector<double> ticks;
        for (double v = std::ceil(rangeLo / step) * step; v <= rangeHi; v += step)
            ticks << v;
        // A pane with guide levels (RSI's 30 and 70) is labelled at them.
        if (levels && !levels->isEmpty())
            ticks = *levels;
        for (double v : std::as_const(ticks)) {
            const double y = std::round(pane.y(v)) + 0.5;
            if (y < pane.rect.top() + m_fontSize / 2 || y > pane.rect.bottom() - m_fontSize / 2)
                continue;
            if (m_grid) {
                p->setPen(s.grid);
                p->drawLine(QPointF(0, y), QPointF(m_plotWidth, y));
            }
            p->setPen(s.dim);
            p->drawText(QRectF(m_plotWidth + 8, y - m_fontSize, m_axisWidth - 10, m_fontSize * 2),
                        Qt::AlignVCenter | Qt::AlignLeft, prices ? formatPrice(v) : formatValue(v));
        }
    };
    p->setRenderHint(QPainter::Antialiasing, false);
    drawAxisFor(main, true);

    // Time labels and vertical grid lines, on round local times.
    {
        static const qint64 steps[] = {60,    300,    900,    1800,    3600,    7200,     10800,    14400, 21600,
                                       43200, 86400,  172800, 432000,  604800,  1209600,  2592000,  7776000,
                                       15552000, 31536000};
        const double wantSeconds = (90.0 + m_fontSize * 2) / m_barSpace * m_interval * 60;
        qint64 step = steps[std::size(steps) - 1];
        for (qint64 st : steps)
            if (st >= wantSeconds) {
                step = st;
                break;
            }
        auto bucket = [&](qint64 t) -> qint64 {
            const QDateTime d = QDateTime::fromSecsSinceEpoch(t);
            if (step >= 2592000) {
                const int months = int(step / 2592000);
                return (d.date().year() * 12 + d.date().month() - 1) / months;
            }
            const qint64 local = t + d.offsetFromUtc();
            if (step >= 604800) // weeks start on Monday
                return (local / 86400 + 3) / (step / 86400);
            return local / step;
        };
        qint64 prev = n > 0 && from > 0 ? bucket(m_shown[from - 1].time) : -1;
        double lastX = -1e9;
        const double axisTop = height() - timeH;
        for (int i = from; i <= to; ++i) {
            const qint64 b = bucket(m_shown[i].time);
            const bool change = b != prev;
            prev = b;
            if (!change)
                continue;
            const double x = std::round(xFor(i)) + 0.5;
            if (x - lastX < 60 || x < 20 || x > m_plotWidth - 20)
                continue;
            lastX = x;
            if (m_grid) {
                p->setPen(s.grid);
                p->drawLine(QPointF(x, 0), QPointF(x, axisTop));
            }
            const QDateTime d = QDateTime::fromSecsSinceEpoch(m_shown[i].time);
            QString label;
            bool strong = false;
            if (step >= 31536000 || (step >= 2592000 && d.date().month() == 1))
                label = d.toString("yyyy"), strong = true;
            else if (step >= 2592000)
                label = d.toString("MMM");
            else if (step >= 86400 && d.date().day() == 1)
                label = d.toString("MMM"), strong = true;
            else if (step >= 86400)
                label = d.toString("d MMM");
            else if (d.time().hour() == 0 && d.time().minute() == 0)
                label = d.toString("d MMM"), strong = true;
            else
                label = d.toString("HH:mm");
            p->setPen(strong ? s.text : s.dim);
            p->drawText(QRectF(x - 50, axisTop, 100, timeH), Qt::AlignCenter, label);
        }
    }

    // Volume under the candles.
    p->save();
    p->setClipRect(main.rect);
    if (m_volume) {
        double maxVol = 0;
        for (int i = from; i <= to; ++i)
            maxVol = std::max(maxVol, m_shown[i].volume);
        if (maxVol > 0) {
            const double h = main.rect.height() * 0.16;
            const double w = std::max(1.0, std::floor(m_barSpace * 0.7));
            QVector<QRectF> up, down;
            for (int i = from; i <= to; ++i) {
                const double vh = m_shown[i].volume / maxVol * h;
                const QRectF r(std::round(xFor(i) - w / 2), main.rect.bottom() - vh, w, vh);
                (m_shown[i].close >= m_shown[i].open ? up : down) << r;
            }
            p->setPen(Qt::NoPen);
            p->setBrush(alpha(s.up, s.light ? 0.25 : 0.28));
            p->drawRects(up);
            p->setBrush(alpha(s.down, s.light ? 0.25 : 0.28));
            p->drawRects(down);
        }
    }

    // Overlays' shading under the candles, then the candles, then the lines.
    p->setRenderHint(QPainter::Antialiasing, true);
    for (const Computed &c : std::as_const(m_computed))
        if (c.def->overlay && !c.hidden && c.def->fillA >= 0)
            drawFill(p, main, c, from, to, s);
    p->setRenderHint(QPainter::Antialiasing, false);
    drawCandles(p, main, s, from, to);
    p->setRenderHint(QPainter::Antialiasing, true);
    for (const Computed &c : std::as_const(m_computed)) {
        if (!c.def->overlay || c.hidden)
            continue;
        for (qsizetype k = 0; k < c.result.lines.size(); ++k)
            drawLine(p, main, c.result.lines[k], c.result.shifts.value(k), from, to, c.colors[k],
                     c.def->outputs[k].width, c.def->outputs[k].style, s);
    }
    p->restore();

    m_main = main;
    drawDrawings(p, s);

    // The last price: a dotted line across and its label on the axis, with
    // room under it for the time left in the forming candle.
    QPointF countdownAt(-1, -1);
    QColor countdownInk = m_countdownColor;
    {
        const Bar &last = (m_series ? m_series->bars : m_testBars).last();
        const QColor color = last.close >= last.open ? s.up : s.down;
        const double y = std::round(main.y(last.close)) + 0.5;
        if (y >= main.rect.top() && y <= main.rect.bottom()) {
            p->setRenderHint(QPainter::Antialiasing, false);
            p->setPen(QPen(alpha(color, 0.8), 1, Qt::DotLine));
            p->drawLine(QPointF(0, y), QPointF(m_plotWidth, y));
            QString text = formatPrice(last.close);
            const bool countdown = m_countdown && m_series;
            const double boxH = countdown ? m_fontSize * 2.6 + 4 : m_fontSize + 8;
            const QRectF box(m_plotWidth + 1, y - (m_fontSize + 8) / 2, m_axisWidth - 1, boxH);
            p->fillRect(box, color);
            const double luma = 0.299 * color.redF() + 0.587 * color.greenF() + 0.114 * color.blueF();
            const QColor ink = luma > 0.6 ? QColor("#000") : QColor("#fff");
            p->setPen(ink);
            p->drawText(QRectF(box.left() + 7, box.top(), box.width() - 8, m_fontSize + 8),
                        Qt::AlignVCenter | Qt::AlignLeft, text);
            countdownAt = countdown ? QPointF(box.left() + 7, box.top() + m_fontSize + 4) : QPointF(-1, -1);
            countdownInk = ink;
        }
    }
    // paint() can run on the render thread; the overlay is moved on the GUI one.
    if (countdownAt != m_countdownPos || countdownInk != m_countdownColor)
        QMetaObject::invokeMethod(this, [this, countdownAt, countdownInk] {
            m_countdownPos = countdownAt;
            m_countdownColor = countdownInk;
            emit countdownChanged();
            tick();
        }, Qt::QueuedConnection);

    // The panes below the price, one per indicator that has its own.
    int paneIndex = 1;
    for (const Computed &c : std::as_const(m_computed)) {
        if (c.def->overlay || c.hidden)
            continue;
        Pane &pane = panes[paneIndex++];
        double lo = c.def->fixedMin, hi = c.def->fixedMax;
        if (!valid(lo) || !valid(hi)) {
            lo = std::numeric_limits<double>::max(), hi = -lo;
            for (qsizetype k = 0; k < c.result.lines.size(); ++k) {
                const Line &line = c.result.lines[k];
                const ind::Style st = c.def->outputs[k].style;
                for (int i = from; i <= std::min<int>(line.size() - 1, to); ++i)
                    if (valid(line[i]))
                        lo = std::min(lo, line[i]), hi = std::max(hi, line[i]);
                if (st == ind::Style::Histogram || st == ind::Style::Momentum || st == ind::Style::Volume)
                    lo = std::min(lo, 0.0), hi = std::max(hi, 0.0);
            }
            if (lo > hi)
                lo = 0, hi = 1;
            const double pad = std::max((hi - lo) * 0.1, 1e-12);
            lo -= pad, hi += pad;
            if (c.def->outputs.first().style == ind::Style::Volume)
                lo = 0;
        }
        pane.min = lo, pane.max = hi;

        p->setRenderHint(QPainter::Antialiasing, false);
        p->setPen(s.border);
        p->drawLine(QPointF(0, pane.rect.top() + 0.5), QPointF(width(), pane.rect.top() + 0.5));
        drawAxisFor(pane, false, &c.def->levels);
        p->save();
        p->setClipRect(pane.rect.adjusted(0, 1, 0, 0));
        p->setPen(QPen(alpha(s.dim, 0.6), 1, Qt::DashLine));
        for (double level : c.def->levels) {
            const double y = std::round(pane.y(level)) + 0.5;
            p->drawLine(QPointF(0, y), QPointF(m_plotWidth, y));
        }
        p->setRenderHint(QPainter::Antialiasing, true);
        if (c.def->levels.size() >= 2 && valid(c.def->fixedMin)) {
            // The band between the outer guides, as RSI shows 30 to 70.
            const double a = pane.y(c.def->levels.first()), b = pane.y(c.def->levels.last());
            p->fillRect(QRectF(0, std::min(a, b), m_plotWidth, std::abs(a - b)), alpha(c.colors.first(), 0.05));
        }
        for (qsizetype k = 0; k < c.result.lines.size(); ++k)
            drawLine(p, pane, c.result.lines[k], c.result.shifts.value(k), from, to, c.colors[k],
                     c.def->outputs[k].width, c.def->outputs[k].style, s);
        p->restore();
    }

    // Axis borders.
    p->setRenderHint(QPainter::Antialiasing, false);
    p->setPen(s.border);
    p->drawLine(QPointF(m_plotWidth + 0.5, 0), QPointF(m_plotWidth + 0.5, height()));
    p->drawLine(QPointF(0, height() - timeH + 0.5), QPointF(width(), height() - timeH + 0.5));

    // Which candle the legends describe: the one under the pointer, or the newest.
    const bool hovering = m_hover && m_mouse.x() < m_plotWidth && m_mouse.y() < height() - timeH;
    int at = n - 1;
    if (hovering)
        at = std::clamp(int(std::lround(indexAt(m_mouse.x()) - 0.5)), 0, n - 1);

    // Crosshair.
    if (hovering) {
        const double x = std::round(xFor(at)) + 0.5;
        p->setPen(QPen(alpha(s.text, 0.45), 1, Qt::DashLine));
        p->drawLine(QPointF(x, 0), QPointF(x, height() - timeH));
        const double y = std::round(m_mouse.y()) + 0.5;
        p->drawLine(QPointF(0, y), QPointF(m_plotWidth, y));
        for (const Pane &pane : std::as_const(panes)) {
            if (!pane.rect.contains(QPointF(1, m_mouse.y())))
                continue;
            const double v = pane.value(m_mouse.y());
            const QRectF box(m_plotWidth + 1, y - (m_fontSize + 8) / 2, m_axisWidth - 1, m_fontSize + 8);
            p->fillRect(box, s.border);
            p->setPen(s.text);
            p->drawText(box.adjusted(7, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft,
                        &pane == &panes.first() ? formatPrice(v) : formatValue(v));
        }
        const QString when = formatTime(m_shown[at].time, true);
        const double tw = fm.horizontalAdvance(when) + 16;
        const QRectF tbox(std::clamp(x - tw / 2, 0.0, m_plotWidth - tw), height() - timeH + 1, tw, timeH - 1);
        p->fillRect(tbox, s.border);
        p->setPen(s.text);
        p->drawText(tbox, Qt::AlignCenter, when);
    }

    // Legends: the candle's prices, then each indicator's values, kept off
    // the price scale on a narrow chart.
    p->setRenderHint(QPainter::Antialiasing, true);
    p->save();
    p->setClipRect(QRectF(0, 0, m_plotWidth - 4, height()));
    const Bar &bar = m_shown[at];
    const QColor dirColor = bar.close >= bar.open ? s.up : s.down;
    double x = 8, y = 6 + m_fontSize;
    auto put = [&](const QString &text, const QColor &color, bool bold = false) {
        QFont f = font;
        f.setBold(bold);
        p->setFont(f);
        p->setPen(color);
        p->drawText(QPointF(x, y), text);
        x += QFontMetricsF(f).horizontalAdvance(text);
    };
    const double prev = at > 0 ? m_shown[at - 1].close : bar.open;
    const double pct = prev > 0 ? 100 * (bar.close - prev) / prev : 0;
    for (const auto &[label, value] : {std::pair{"O", bar.open}, {"H", bar.high}, {"L", bar.low}, {"C", bar.close}}) {
        put(QString(label) + ' ', s.dim);
        put(formatPrice(value) + "  ", dirColor);
    }
    put(QString("%1%2%").arg(pct >= 0 ? "+" : "").arg(QLocale().toString(pct, 'f', 2)), dirColor);
    put("   " + tr("Vol") + ' ', s.dim);
    put(formatValue(bar.volume), s.text);

    auto legendFor = [&](const Computed &c, double lx, double ly) {
        x = lx, y = ly;
        QStringList params;
        for (double v : c.params)
            params << QLocale().toString(v, 'g', 4);
        put(c.def->shortName + (params.isEmpty() ? QString() : ' ' + params.join(' ')) + "  ",
            c.hidden ? alpha(s.dim, 0.6) : s.dim);
        if (c.hidden)
            return;
        for (qsizetype k = 0; k < c.result.lines.size(); ++k) {
            const int idx = at - c.result.shifts.value(k);
            const double v = idx >= 0 && idx < c.result.lines[k].size() ? c.result.lines[k][idx] : NaN;
            if (!valid(v) && c.result.lines.size() > 3)
                continue;
            put((c.def->overlay ? formatPrice(v) : formatValue(v)) + "  ", c.colors[k]);
        }
    };
    double ly = 6 + m_fontSize * 2.5;
    for (const Computed &c : std::as_const(m_computed)) {
        if (!c.def->overlay)
            continue;
        legendFor(c, 8, ly);
        ly += m_fontSize * 1.5;
    }
    paneIndex = 1;
    for (const Computed &c : std::as_const(m_computed))
        if (!c.def->overlay && !c.hidden)
            legendFor(c, 8, panes[paneIndex++].rect.top() + m_fontSize + 5);
    p->restore();
    p->setFont(font);

    if (m_series && !m_series->error.isEmpty()) {
        p->setPen(s.down);
        p->drawText(main.rect.adjusted(8, 0, -8, -8), Qt::AlignBottom | Qt::AlignLeft, m_series->error);
    }
}

void ChartView::drawCandles(QPainter *p, const Pane &pane, const Scheme &s, int from, int to) {
    const double bodyW = std::max(1.0, std::floor(m_barSpace * 0.72) - (int(m_barSpace * 0.72) % 2 == 0 ? 1 : 0));
    if (m_chartType == "line" || m_chartType == "area") {
        QPolygonF line;
        for (int i = from; i <= to; ++i)
            line << QPointF(xFor(i), pane.y(m_shown[i].close));
        if (line.size() < 2)
            return;
        p->setRenderHint(QPainter::Antialiasing, true);
        const QColor c = s.palette.value(0, s.accent);
        if (m_chartType == "area") {
            QPolygonF area = line;
            area << QPointF(line.last().x(), pane.rect.bottom()) << QPointF(line.first().x(), pane.rect.bottom());
            QLinearGradient g(0, pane.rect.top(), 0, pane.rect.bottom());
            g.setColorAt(0, alpha(c, 0.35));
            g.setColorAt(1, alpha(c, 0.02));
            p->setPen(Qt::NoPen);
            p->setBrush(g);
            p->drawPolygon(area);
        }
        p->setPen(QPen(c, 2));
        p->setBrush(Qt::NoBrush);
        p->drawPolyline(line);
        return;
    }

    QVector<QLineF> upWicks, downWicks;
    QVector<QRectF> upBodies, downBodies;
    upWicks.reserve(to - from + 1);
    downWicks.reserve(to - from + 1);
    const bool bars = m_chartType == "bars" || m_barSpace < 3;
    for (int i = from; i <= to; ++i) {
        const Bar &b = m_shown[i];
        const bool up = b.close >= b.open;
        const double x = std::round(xFor(i)) + 0.5;
        const double yo = pane.y(b.open), yc = pane.y(b.close);
        (up ? upWicks : downWicks) << QLineF(x, pane.y(b.high), x, pane.y(b.low));
        if (bars) {
            const double tick = std::max(1.0, std::floor(bodyW / 2));
            if (m_barSpace >= 3)
                (up ? upWicks : downWicks) << QLineF(x - tick, std::round(yo) + 0.5, x, std::round(yo) + 0.5)
                                           << QLineF(x, std::round(yc) + 0.5, x + tick, std::round(yc) + 0.5);
            continue;
        }
        const double top = std::round(std::min(yo, yc)), bottom = std::round(std::max(yo, yc));
        (up ? upBodies : downBodies) << QRectF(x - 0.5 - std::floor(bodyW / 2), top, bodyW, std::max(1.0, bottom - top));
    }
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(s.up, 1));
    p->drawLines(upWicks);
    p->setPen(QPen(s.down, 1));
    p->drawLines(downWicks);
    if (bars)
        return;
    const bool hollow = m_chartType == "hollow";
    p->setPen(Qt::NoPen);
    p->setBrush(s.down);
    p->drawRects(downBodies);
    if (hollow) {
        // Hollow up candles: the background inside an outline.
        p->setBrush(s.bg);
        p->setPen(QPen(s.up, 1));
        for (QRectF &r : upBodies)
            r.adjust(0.5, 0.5, -0.5, -0.5);
        p->drawRects(upBodies);
    } else {
        p->setBrush(s.up);
        p->drawRects(upBodies);
    }
}

void ChartView::drawLine(QPainter *p, const Pane &pane, const Line &line, int shift, int from, int to,
                         const QColor &color, double width, ind::Style style, const Scheme &s) {
    const int lo = std::max(0, from - shift - 1), hi = std::min<int>(line.size() - 1, to - shift + 1);
    if (lo > hi)
        return;
    const double w = std::max(1.0, std::floor(m_barSpace * 0.6));
    switch (style) {
    case ind::Style::Histogram:
    case ind::Style::Momentum:
    case ind::Style::Volume: {
        p->setRenderHint(QPainter::Antialiasing, false);
        const double zero = pane.y(0);
        p->setPen(Qt::NoPen);
        for (int i = lo; i <= hi; ++i) {
            if (!valid(line[i]))
                continue;
            QColor c;
            if (style == ind::Style::Volume)
                c = alpha(m_shown.value(i).close >= m_shown.value(i).open ? s.up : s.down, 0.55);
            else if (style == ind::Style::Histogram)
                c = alpha(line[i] >= 0 ? s.up : s.down, 0.75);
            else {
                const bool rising = i > 0 && valid(line[i - 1]) && line[i] >= line[i - 1];
                c = line[i] >= 0 ? alpha(s.up, rising ? 0.9 : 0.45) : alpha(s.down, rising ? 0.45 : 0.9);
            }
            const double y = pane.y(line[i]);
            p->setBrush(c);
            p->drawRect(QRectF(std::round(xFor(i + shift) - w / 2), std::min(y, zero), w, std::max(1.0, std::abs(zero - y))));
        }
        p->setRenderHint(QPainter::Antialiasing, true);
        return;
    }
    case ind::Style::Dots: {
        p->setPen(Qt::NoPen);
        p->setBrush(color);
        const double r = std::clamp(m_barSpace * 0.18, 1.0, 2.5);
        for (int i = lo; i <= hi; ++i)
            if (valid(line[i]))
                p->drawEllipse(QPointF(xFor(i + shift), pane.y(line[i])), r, r);
        return;
    }
    case ind::Style::Connect: {
        QPolygonF points;
        // Reach past the screen on both sides, so a segment crossing the
        // edge is still drawn.
        int first = lo, last = hi;
        while (first > 0 && !valid(line[first]))
            --first;
        while (last < line.size() - 1 && !valid(line[last]))
            ++last;
        for (int i = first; i <= last; ++i)
            if (valid(line[i]))
                points << QPointF(xFor(i + shift), pane.y(line[i]));
        p->setPen(QPen(color, width));
        p->setBrush(Qt::NoBrush);
        p->drawPolyline(points);
        return;
    }
    case ind::Style::Line:
        break;
    }
    p->setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    QPolygonF run;
    auto flush = [&] {
        if (run.size() > 1)
            p->drawPolyline(run);
        run.clear();
    };
    for (int i = lo; i <= hi; ++i) {
        if (!valid(line[i])) {
            flush();
            continue;
        }
        run << QPointF(xFor(i + shift), pane.y(line[i]));
    }
    flush();
}

void ChartView::drawFill(QPainter *p, const Pane &pane, const Computed &c, int from, int to, const Scheme &s) {
    const Line &a = c.result.lines.value(c.def->fillA), &b = c.result.lines.value(c.def->fillB);
    const int sa = c.result.shifts.value(c.def->fillA), sb = c.result.shifts.value(c.def->fillB);
    if (sa != sb || a.isEmpty())
        return;
    const int lo = std::max(0, from - sa - 1), hi = std::min<int>(a.size() - 1, to - sa + 1);
    p->setPen(Qt::NoPen);
    if (c.def->cloud) {
        for (int i = lo; i < hi; ++i) {
            if (!valid(a[i]) || !valid(b[i]) || !valid(a[i + 1]) || !valid(b[i + 1]))
                continue;
            const double x0 = xFor(i + sa), x1 = xFor(i + 1 + sa);
            QPolygonF quad{QPointF(x0, pane.y(a[i])), QPointF(x1, pane.y(a[i + 1])), QPointF(x1, pane.y(b[i + 1])),
                           QPointF(x0, pane.y(b[i]))};
            p->setBrush(alpha(a[i] >= b[i] ? s.up : s.down, 0.16));
            p->drawPolygon(quad);
        }
        return;
    }
    p->setBrush(alpha(c.colors.value(c.def->fillA), 0.08));
    QPolygonF top, bottom;
    auto flush = [&] {
        if (top.size() > 1) {
            std::reverse(bottom.begin(), bottom.end());
            p->drawPolygon(top + bottom);
        }
        top.clear(), bottom.clear();
    };
    for (int i = lo; i <= hi; ++i) {
        if (!valid(a[i]) || !valid(b[i])) {
            flush();
            continue;
        }
        top << QPointF(xFor(i + sa), pane.y(a[i]));
        bottom << QPointF(xFor(i + sa), pane.y(b[i]));
    }
    flush();
}

ChartView::Zone ChartView::zoneAt(const QPointF &pos) const {
    if (pos.x() >= m_plotWidth)
        return Zone::PriceAxis;
    if (pos.y() >= height() - (m_fontSize + 12))
        return Zone::TimeAxis;
    return Zone::Plot;
}

void ChartView::mousePressEvent(QMouseEvent *event) {
    emit activated();
    if (pressDrawing(event))
        return;
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    m_dragZone = zoneAt(event->position());
    m_dragFrom = event->position();
    m_dragScroll = m_scroll;
    m_dragSpace = m_barSpace;
    m_dragMin = m_min, m_dragMax = m_max;
    m_dragging = true;
    setKeepMouseGrab(true);
    event->accept();
}

void ChartView::mouseMoveEvent(QMouseEvent *event) {
    if (m_placing) {
        m_mouse = event->position();
        placeAt(event->position(), false);
        return;
    }
    if (m_editPart != Part::None) {
        const QPointF d = event->position() - m_dragFrom;
        Drawing next = m_editFrom;
        if (m_editPart != Part::P2) {
            const QPointF a = toScreen(m_editFrom.t1, m_editFrom.p1) + d;
            fromScreen(a, next.t1, next.p1);
        }
        if (m_editPart != Part::P1) {
            const QPointF b = toScreen(m_editFrom.t2, m_editFrom.p2) + d;
            fromScreen(b, next.t2, next.p2);
        }
        Drawings::instance()->update(m_symbol, next);
        return;
    }
    if (!m_dragging)
        return;
    const QPointF d = event->position() - m_dragFrom;
    m_mouse = event->position();
    m_hover = true;
    switch (m_dragZone) {
    case Zone::Plot: {
        const double n = m_shown.size();
        m_scroll = std::clamp(m_dragScroll + d.x() / m_barSpace, -std::max(10.0, m_plotWidth / m_barSpace / 2),
                              std::max(0.0, n - 5));
        if (!m_autoScale && m_mainRect.height() > 0) {
            const double shift = d.y() / m_mainRect.height() * (m_dragMax - m_dragMin);
            m_min = m_dragMin + shift, m_max = m_dragMax + shift;
        }
        break;
    }
    case Zone::PriceAxis: {
        // Dragging the price scale stretches it around its middle.
        const double factor = std::exp(d.y() * 0.006);
        const double mid = (m_dragMin + m_dragMax) / 2, half = (m_dragMax - m_dragMin) / 2 * factor;
        m_min = mid - half, m_max = mid + half;
        m_autoScale = false;
        break;
    }
    case Zone::TimeAxis:
        m_barSpace = std::clamp(m_dragSpace * std::exp(-d.x() * 0.008), 1.0, 64.0);
        break;
    }
    update();
}

void ChartView::mouseReleaseEvent(QMouseEvent *event) {
    if (m_placing == 1) {
        // A drag places both points; a click leaves the second for the next click.
        const QPointF d = event->position() - m_placeFrom;
        if (std::hypot(d.x(), d.y()) > 4)
            placeAt(event->position(), true);
        else
            m_placing = 2;
    }
    m_editPart = Part::None;
    m_dragging = false;
    setKeepMouseGrab(false);
    event->accept();
}

void ChartView::mouseDoubleClickEvent(QMouseEvent *event) {
    if (zoneAt(event->position()) == Zone::PriceAxis)
        m_autoScale = true;
    else
        resetView();
    update();
    event->accept();
}

void ChartView::wheelEvent(QWheelEvent *event) {
    const QPoint delta = event->angleDelta();
    if (std::abs(delta.x()) > std::abs(delta.y()) || event->modifiers() & Qt::ShiftModifier) {
        const int d = std::abs(delta.x()) > std::abs(delta.y()) ? delta.x() : delta.y();
        pan(d / 120.0 * std::max(1.0, 40 / m_barSpace));
        event->accept();
        return;
    }
    // Zoom around the candle under the pointer, so it stays where it is.
    const double x = std::min(event->position().x(), m_plotWidth);
    const double anchor = indexAt(x);
    m_barSpace = std::clamp(m_barSpace * std::pow(1.0015, delta.y()), 1.0, 64.0);
    const double right = anchor + (m_plotWidth - x) / m_barSpace - 0.5;
    const double n = m_shown.size();
    m_scroll = std::clamp(n - 1 + kRightMargin - right, -std::max(10.0, m_plotWidth / m_barSpace / 2),
                          std::max(0.0, n - 5));
    update();
    event->accept();
}

void ChartView::hoverMoveEvent(QHoverEvent *event) {
    m_mouse = event->position();
    m_hover = true;
    if (m_placing == 2)
        placeAt(event->position(), false);
    update();
}

void ChartView::hoverLeaveEvent(QHoverEvent *) {
    m_hover = false;
    update();
}

// ---- Drawings ----

namespace {
const double kFibLevels[] = {0, 0.236, 0.382, 0.5, 0.618, 0.786, 1};

double distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b) {
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    const double t = len2 > 0 ? std::clamp(QPointF::dotProduct(p - a, ab) / len2, 0.0, 1.0) : 0;
    const QPointF q = a + t * ab;
    return std::hypot(p.x() - q.x(), p.y() - q.y());
}

bool twoPoint(const QString &type) { return type != "hline" && type != "vline"; }
} // namespace

double ChartView::indexForTime(double t) const {
    const int n = m_shown.size();
    if (n == 0)
        return 0;
    const double step = double(m_interval) * 60;
    if (t <= m_shown.first().time)
        return (t - m_shown.first().time) / step;
    if (t >= m_shown.last().time)
        return n - 1 + (t - m_shown.last().time) / step;
    const auto it = std::upper_bound(m_shown.begin(), m_shown.end(), t,
                                     [](double v, const Bar &b) { return v < double(b.time); });
    const int i = int(it - m_shown.begin()) - 1;
    const double span = double(m_shown[i + 1].time - m_shown[i].time);
    return i + (span > 0 ? (t - m_shown[i].time) / span : 0);
}

double ChartView::timeForIndex(double index) const {
    const int n = m_shown.size();
    if (n == 0)
        return 0;
    const double step = double(m_interval) * 60;
    if (index <= 0)
        return m_shown.first().time + index * step;
    if (index >= n - 1)
        return m_shown.last().time + (index - (n - 1)) * step;
    const int i = int(std::floor(index));
    return m_shown[i].time + (index - i) * double(m_shown[i + 1].time - m_shown[i].time);
}

QPointF ChartView::toScreen(double t, double price) const { return {xFor(indexForTime(t)), m_main.y(price)}; }

void ChartView::fromScreen(const QPointF &pt, double &t, double &price) const {
    t = timeForIndex(indexAt(pt.x()));
    price = m_main.value(pt.y());
}

void ChartView::setTool(const QString &tool) {
    if (tool == m_tool)
        return;
    m_tool = tool;
    m_placing = 0;
    setCursor(QCursor(tool.isEmpty() ? Qt::ArrowCursor : Qt::CrossCursor));
    update();
    emit toolChanged();
}

void ChartView::select(int id) {
    if (id == m_selected)
        return;
    m_selected = id;
    update();
    emit selectionChanged();
}

bool ChartView::deleteSelected() {
    if (!m_selected)
        return false;
    const int id = m_selected;
    select(0);
    return Drawings::instance()->remove(m_symbol, id);
}

bool ChartView::cancelDrawing() {
    if (m_placing) {
        m_placing = 0;
        update();
        return true;
    }
    if (!m_tool.isEmpty()) {
        setTool({});
        return true;
    }
    if (m_selected) {
        select(0);
        return true;
    }
    return false;
}

void ChartView::clearDrawings() {
    select(0);
    Drawings::instance()->clear(m_symbol);
}

ChartView::Part ChartView::hitTest(const QPointF &pos, int &id) const {
    const QVector<Drawing> list = Drawings::instance()->on(m_symbol);
    const double near = 6;
    // The selected drawing's handles first, then the newest drawing on top.
    for (int pass = 0; pass < 2; ++pass)
        for (int k = list.size() - 1; k >= 0; --k) {
            const Drawing &d = list[k];
            if ((pass == 0) != (d.id == m_selected))
                continue;
            const QPointF a = toScreen(d.t1, d.p1), b = toScreen(d.t2, d.p2);
            auto hit = [&](Part part) {
                id = d.id;
                return part;
            };
            if (twoPoint(d.type)) {
                if (std::hypot(pos.x() - a.x(), pos.y() - a.y()) <= near + 2)
                    return hit(Part::P1);
                if (std::hypot(pos.x() - b.x(), pos.y() - b.y()) <= near + 2)
                    return hit(Part::P2);
            }
            if (d.type == "hline" && std::abs(pos.y() - a.y()) <= near)
                return hit(Part::Body);
            if (d.type == "vline" && std::abs(pos.x() - a.x()) <= near)
                return hit(Part::Body);
            if (d.type == "trend" && distanceToSegment(pos, a, b) <= near)
                return hit(Part::Body);
            if (d.type == "ray") {
                const QPointF dir = b - a;
                const double len = std::hypot(dir.x(), dir.y());
                const QPointF far = len > 0 ? a + dir / len * (width() + height()) * 2 : b;
                if (distanceToSegment(pos, a, far) <= near)
                    return hit(Part::Body);
            }
            if (d.type == "rect") {
                const QRectF r = QRectF(a, b).normalized();
                const bool onEdge = r.adjusted(-near, -near, near, near).contains(pos) &&
                                    !r.adjusted(near, near, -near, -near).contains(pos);
                if (onEdge)
                    return hit(Part::Body);
            }
            if (d.type == "fib") {
                const double x0 = std::min(a.x(), b.x()), x1 = std::max(a.x(), b.x());
                for (double level : kFibLevels) {
                    const double y = m_main.y(d.p2 + (d.p1 - d.p2) * level);
                    if (pos.x() >= x0 - near && pos.x() <= x1 + near && std::abs(pos.y() - y) <= near)
                        return hit(Part::Body);
                }
            }
        }
    id = 0;
    return Part::None;
}

void ChartView::placeAt(const QPointF &pos, bool finish) {
    fromScreen(pos, m_draft.t2, m_draft.p2);
    if (finish) {
        m_placing = 0;
        const int id = Drawings::instance()->add(m_symbol, m_draft);
        setTool({});
        select(id);
    }
    update();
}

bool ChartView::pressDrawing(QMouseEvent *event) {
    const QPointF pos = event->position();
    const bool inPlot = m_shown.size() && zoneAt(pos) == Zone::Plot && m_mainRect.contains(QPointF(1, pos.y()));
    if (event->button() == Qt::RightButton) {
        int id = 0;
        if (inPlot && m_tool.isEmpty() && hitTest(pos, id) != Part::None) {
            if (m_selected == id)
                select(0);
            Drawings::instance()->remove(m_symbol, id);
            event->accept();
            return true;
        }
        if (m_placing || !m_tool.isEmpty()) {
            cancelDrawing();
            event->accept();
            return true;
        }
        return false;
    }
    if (event->button() != Qt::LeftButton || !inPlot)
        return false;
    if (m_placing == 2) {
        placeAt(pos, true);
        event->accept();
        return true;
    }
    if (!m_tool.isEmpty()) {
        Drawing d;
        d.type = m_tool;
        fromScreen(pos, d.t1, d.p1);
        d.t2 = d.t1, d.p2 = d.p1;
        if (!twoPoint(m_tool)) {
            const int id = Drawings::instance()->add(m_symbol, d);
            setTool({});
            select(id);
        } else {
            m_draft = d;
            m_placing = 1;
            m_placeFrom = pos;
            setKeepMouseGrab(true);
        }
        event->accept();
        return true;
    }
    int id = 0;
    const Part part = hitTest(pos, id);
    if (part != Part::None) {
        select(id);
        m_editPart = part;
        m_editFrom = *Drawings::instance()->find(m_symbol, id);
        m_dragFrom = pos;
        setKeepMouseGrab(true);
        event->accept();
        return true;
    }
    select(0);
    return false;
}

void ChartView::drawDrawings(QPainter *p, const Scheme &s) {
    const QVector<Drawing> list = Drawings::instance()->on(m_symbol);
    if (list.isEmpty() && !m_placing)
        return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setClipRect(QRectF(0, m_main.rect.top(), m_plotWidth, m_main.rect.height()));
    for (const Drawing &d : list)
        drawOne(p, d, s, d.id == m_selected, false);
    if (m_placing) {
        Drawing draft = m_draft;
        draft.type = m_tool;
        drawOne(p, draft, s, true, false);
    }
    p->setClipping(false);
    for (const Drawing &d : list)
        drawOne(p, d, s, false, true);
    p->restore();
}

void ChartView::drawOne(QPainter *p, const Drawing &d, const Scheme &s, bool selected, bool axisLabels) {
    const QColor ink = s.accent;
    const QPointF a = toScreen(d.t1, d.p1), b = toScreen(d.t2, d.p2);
    QFont small = p->font();
    small.setPixelSize(std::max(9, m_fontSize - 1));

    if (axisLabels) {
        // A horizontal line's price on the axis, like the last price's.
        if (d.type != "hline" || a.y() < m_main.rect.top() || a.y() > m_main.rect.bottom())
            return;
        const QRectF box(m_plotWidth + 1, a.y() - (m_fontSize + 8) / 2, m_axisWidth - 1, m_fontSize + 8);
        p->fillRect(box, ink);
        const double luma = 0.299 * ink.redF() + 0.587 * ink.greenF() + 0.114 * ink.blueF();
        p->setPen(luma > 0.6 ? QColor("#000") : QColor("#fff"));
        p->drawText(box.adjusted(7, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, formatPrice(d.p1));
        return;
    }

    p->setPen(QPen(ink, selected ? 2 : 1.4));
    p->setBrush(Qt::NoBrush);
    if (d.type == "trend") {
        p->drawLine(a, b);
    } else if (d.type == "ray") {
        const QPointF dir = b - a;
        const double len = std::hypot(dir.x(), dir.y());
        p->drawLine(a, len > 0 ? a + dir / len * (width() + height()) * 2 : b);
    } else if (d.type == "hline") {
        p->drawLine(QPointF(0, a.y()), QPointF(m_plotWidth, a.y()));
    } else if (d.type == "vline") {
        p->drawLine(QPointF(a.x(), m_main.rect.top()), QPointF(a.x(), m_main.rect.bottom()));
    } else if (d.type == "rect") {
        QColor fill = ink;
        fill.setAlphaF(0.12);
        p->setBrush(fill);
        p->drawRect(QRectF(a, b).normalized());
        p->setBrush(Qt::NoBrush);
    } else if (d.type == "fib") {
        const double x0 = std::min(a.x(), b.x()), x1 = std::max(a.x(), b.x());
        p->setFont(small);
        int k = 0;
        for (double level : kFibLevels) {
            const double price = d.p2 + (d.p1 - d.p2) * level;
            const double y = m_main.y(price);
            const QColor c = s.palette.value(k++ % std::max<qsizetype>(1, s.palette.size()), ink);
            p->setPen(QPen(c, selected ? 1.6 : 1.1));
            p->drawLine(QPointF(x0, y), QPointF(x1, y));
            p->drawText(QPointF(x0 + 4, y - 3),
                        QStringLiteral("%1  %2").arg(QLocale().toString(level, 'f', 3), formatPrice(price)));
        }
        p->setPen(QPen(ink, 1, Qt::DashLine));
        p->drawLine(a, b);
    }

    if (selected) {
        p->setPen(QPen(ink, 1.5));
        p->setBrush(s.bg);
        if (twoPoint(d.type)) {
            p->drawEllipse(a, 4, 4);
            p->drawEllipse(b, 4, 4);
        } else if (d.type == "hline") {
            p->drawEllipse(QPointF(m_plotWidth / 2, a.y()), 4, 4);
        } else {
            p->drawEllipse(QPointF(a.x(), m_main.rect.center().y()), 4, 4);
        }
        p->setBrush(Qt::NoBrush);
    }
}

void ChartView::clickForTest(const QPointF &at, bool right) {
    const Qt::MouseButton button = right ? Qt::RightButton : Qt::LeftButton;
    QMouseEvent press(QEvent::MouseButtonPress, at, at, button, button, Qt::NoModifier);
    mousePressEvent(&press);
    QMouseEvent release(QEvent::MouseButtonRelease, at, at, button, Qt::NoButton, Qt::NoModifier);
    mouseReleaseEvent(&release);
}

void ChartView::dragForTest(const QPointF &from, const QPointF &to) {
    QMouseEvent press(QEvent::MouseButtonPress, from, from, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mousePressEvent(&press);
    QMouseEvent move(QEvent::MouseMove, to, to, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    mouseMoveEvent(&move);
    QMouseEvent release(QEvent::MouseButtonRelease, to, to, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    mouseReleaseEvent(&release);
}

QPointF ChartView::pointForTest(double time, double price) const { return toScreen(time, price); }
