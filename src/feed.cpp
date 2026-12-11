#include "feed.h"

#include <QDateTime>
#include <QTimeZone>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrl>
#include <algorithm>

namespace {

MarketFeed *g_instance = nullptr;

const char *kRest = "https://api.kraken.com/0/public/";
const char *kSocket = "wss://ws.kraken.com/v2";

// Kraken quotes prices as strings; a few numbers arrive bare.
double number(const QJsonValue &v) { return v.isString() ? v.toString().toDouble() : v.toDouble(); }

// "2026-12-11T14:05:00.000000000Z": Qt's ISO parser stops at milliseconds,
// so only the whole seconds are read.
qint64 isoSeconds(const QString &text) {
    QDateTime t = QDateTime::fromString(text.left(19), "yyyy-MM-ddTHH:mm:ss");
    t.setTimeZone(QTimeZone::UTC);
    return t.isValid() ? t.toSecsSinceEpoch() : 0;
}

constexpr int kMaxBars = 5000;

} // namespace

bool Series::merge(Bars &bars, const Bar &bar) {
    if (bar.time <= 0)
        return false;
    if (bars.isEmpty() || bar.time > bars.last().time) {
        bars.append(bar);
        if (bars.size() > kMaxBars)
            bars.remove(0, bars.size() - kMaxBars);
        return true;
    }
    auto it = std::lower_bound(bars.begin(), bars.end(), bar.time,
                               [](const Bar &b, qint64 t) { return b.time < t; });
    if (it != bars.end() && it->time == bar.time) {
        *it = bar;
        return true;
    }
    bars.insert(it, bar);
    return true;
}

MarketFeed::MarketFeed(QObject *parent, bool network) : QObject(parent), m_network(network) {
    if (!g_instance)
        g_instance = this;
    m_gate.setSingleShot(true);
    // Kraken allows about one public call a second; spacing them a little
    // under that keeps a desk of nine charts from being turned away.
    m_gate.setInterval(450);
    connect(&m_gate, &QTimer::timeout, this, &MarketFeed::pump);

    m_reconnect.setSingleShot(true);
    connect(&m_reconnect, &QTimer::timeout, this, &MarketFeed::connectSocket);
    connect(&m_socket, &QWebSocket::connected, this, [this] {
        m_backoff = 1000;
        setState("live");
        for (Series *s : std::as_const(m_series))
            if (s->refs > 0) {
                subscribe(s, true);
                // Candles missed while disconnected come back from history.
                if (!s->bars.isEmpty())
                    load(s);
            }
    });
    connect(&m_socket, &QWebSocket::disconnected, this, [this] {
        setState("offline");
        bool wanted = false;
        for (Series *s : std::as_const(m_series))
            wanted = wanted || s->refs > 0;
        if (wanted && m_network) {
            m_reconnect.start(m_backoff);
            m_backoff = std::min(m_backoff * 2, 30000);
        }
    });
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &MarketFeed::handleSocketMessage);

    if (m_network) {
        get("AssetPairs", [this](const QByteArray &body, const QString &error) {
            if (!error.isEmpty()) {
                m_marketsError = error;
                emit marketsChanged();
                return;
            }
            handlePairs(body);
            refreshTickers();
        });
    }
}

MarketFeed::~MarketFeed() {
    if (g_instance == this)
        g_instance = nullptr;
    m_socket.abort();
}

MarketFeed *MarketFeed::existing() { return g_instance; }

MarketFeed *MarketFeed::instance() {
    if (!g_instance)
        g_instance = new MarketFeed();
    return g_instance;
}

QVariantList MarketFeed::intervals() const {
    QVariantList list;
    for (int m : {1, 5, 15, 30, 60, 240, 1440, 10080, 21600})
        list << QVariantMap{{"minutes", m}, {"label", intervalLabel(m)}};
    return list;
}

QString MarketFeed::label(int minutes) {
    if (minutes < 60)
        return QString::number(minutes) + "m";
    if (minutes < 1440)
        return QString::number(minutes / 60) + "h";
    if (minutes < 10080)
        return QString::number(minutes / 1440) + "D";
    if (minutes == 10080)
        return "1W";
    return QString::number(minutes / 1440) + "D";
}

Series *MarketFeed::acquire(const QString &symbol, int interval) {
    const QString key = keyFor(symbol, interval);
    Series *s = m_series.value(key);
    if (!s) {
        s = new Series(symbol, interval, this);
        m_series.insert(key, s);
    }
    if (s->expiry)
        s->expiry->stop();
    if (s->refs++ == 0) {
        if (s->bars.isEmpty() || !s->error.isEmpty())
            load(s);
        subscribe(s, true);
    }
    return s;
}

void MarketFeed::release(Series *s) {
    if (!s || --s->refs > 0)
        return;
    // Kept a minute, so switching desks back and forth doesn't reload.
    if (!s->expiry) {
        s->expiry = new QTimer(s);
        s->expiry->setSingleShot(true);
        s->expiry->setInterval(60000);
        connect(s->expiry, &QTimer::timeout, this, [this, s] {
            if (s->refs > 0)
                return;
            subscribe(s, false);
            m_series.remove(keyFor(s->symbol, s->interval));
            s->deleteLater();
        });
    }
    s->expiry->start();
}

void MarketFeed::get(const QString &path, std::function<void(const QByteArray &, const QString &)> done) {
    if (!m_network)
        return;
    m_queue.enqueue({path, std::move(done)});
    if (!m_gate.isActive())
        pump();
}

void MarketFeed::pump() {
    if (m_queue.isEmpty())
        return;
    Request request = m_queue.dequeue();
    QNetworkRequest req{QUrl(QString(kRest) + request.path)};
    req.setHeader(QNetworkRequest::UserAgentHeader, "osprey");
    req.setTransferTimeout(20000);
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, request] {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            request.done(body, reply->errorString());
            return;
        }
        // Turned away for asking too often: wait and ask again.
        if (body.contains("EGeneral:Too many requests") || body.contains("EAPI:Rate limit")) {
            QTimer::singleShot(3000, this, [this, request] { get(request.path, request.done); });
            return;
        }
        request.done(body, {});
    });
    m_gate.start();
}

void MarketFeed::load(Series *s) {
    QPointer<Series> guard(s);
    get(QString("OHLC?pair=%1&interval=%2").arg(QString(QUrl::toPercentEncoding(s->symbol, "/"))).arg(s->interval),
        [this, guard](const QByteArray &body, const QString &netError) {
            if (!guard)
                return;
            Series *s = guard;
            QString error = netError;
            Bars bars;
            if (error.isEmpty())
                bars = parseOhlc(body, &error);
            s->loading = false;
            if (!error.isEmpty()) {
                s->error = error;
                emit s->changed();
                // A dropped connection is retried; a market Kraken doesn't
                // know isn't.
                if (!netError.isEmpty())
                    QTimer::singleShot(10000, this, [this, guard] {
                        if (guard && guard->refs > 0 && !guard->error.isEmpty())
                            load(guard);
                    });
                return;
            }
            s->error.clear();
            // Live candles that arrived while the history was on its way
            // are newer than its last one; keep them.
            Bars live = s->bars;
            s->bars = bars;
            for (const Bar &b : std::as_const(live))
                if (b.time >= (bars.isEmpty() ? 0 : bars.last().time))
                    Series::merge(s->bars, b);
            emit s->changed();
        });
}

void MarketFeed::subscribe(Series *s, bool on) {
    if (!m_network)
        return;
    if (m_socket.state() == QAbstractSocket::UnconnectedState) {
        if (on && !m_reconnect.isActive())
            connectSocket();
        return;
    }
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    QJsonObject params{{"channel", "ohlc"}, {"symbol", QJsonArray{s->symbol}}, {"interval", s->interval}};
    if (on)
        params["snapshot"] = false;
    const QJsonObject message{{"method", on ? "subscribe" : "unsubscribe"}, {"params", params}};
    m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

void MarketFeed::connectSocket() {
    if (!m_network || m_socket.state() != QAbstractSocket::UnconnectedState)
        return;
    setState("connecting");
    m_socket.open(QUrl(kSocket));
}

void MarketFeed::setState(const QString &state) {
    if (state == m_state)
        return;
    m_state = state;
    emit stateChanged();
}

Bars MarketFeed::parseOhlc(const QByteArray &json, QString *error) {
    Bars bars;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonArray errors = root.value("error").toArray();
    if (!errors.isEmpty()) {
        if (error)
            *error = errors.first().toString();
        return bars;
    }
    const QJsonObject result = root.value("result").toObject();
    for (auto it = result.begin(); it != result.end(); ++it) {
        if (it.key() == "last" || !it.value().isArray())
            continue;
        for (const QJsonValue &row : it.value().toArray()) {
            const QJsonArray r = row.toArray();
            if (r.size() < 7)
                continue;
            Bar b;
            b.time = qint64(r[0].toDouble());
            b.open = number(r[1]), b.high = number(r[2]), b.low = number(r[3]), b.close = number(r[4]);
            b.volume = number(r[6]);
            bars << b;
        }
        break;
    }
    if (bars.isEmpty() && error && error->isEmpty())
        *error = root.isEmpty() ? QStringLiteral("Kraken sent something unreadable") : QStringLiteral("No candles");
    return bars;
}

QString MarketFeed::symbolFor(const QString &wsname) {
    // Kraken's older names for bitcoin and dogecoin; its WebSocket v2 and
    // the site use the common ones.
    QStringList parts = wsname.split('/');
    for (QString &p : parts) {
        if (p == "XBT")
            p = "BTC";
        else if (p == "XDG")
            p = "DOGE";
    }
    return parts.join('/');
}

void MarketFeed::handleSocketMessage(const QString &message) {
    const QJsonObject root = QJsonDocument::fromJson(message.toUtf8()).object();
    if (root.value("channel").toString() != "ohlc")
        return;
    QHash<Series *, bool> touched;
    for (const QJsonValue &v : root.value("data").toArray()) {
        const QJsonObject d = v.toObject();
        Series *s = m_series.value(keyFor(d.value("symbol").toString(), d.value("interval").toInt()));
        if (!s)
            continue;
        Bar b;
        b.time = isoSeconds(d.value("interval_begin").toString());
        b.open = number(d.value("open")), b.high = number(d.value("high"));
        b.low = number(d.value("low")), b.close = number(d.value("close"));
        b.volume = number(d.value("volume"));
        if (Series::merge(s->bars, b))
            touched.insert(s, true);
    }
    for (auto it = touched.begin(); it != touched.end(); ++it)
        emit it.key()->changed();
}

void MarketFeed::handlePairs(const QByteArray &json) {
    const QJsonObject result = QJsonDocument::fromJson(json).object().value("result").toObject();
    for (auto it = result.begin(); it != result.end(); ++it) {
        const QJsonObject p = it.value().toObject();
        if (p.value("status").toString("online") != "online" || it.key().endsWith(".d"))
            continue;
        const QString ws = p.value("wsname").toString();
        if (!ws.contains('/'))
            continue;
        Market m;
        m.key = it.key();
        m.symbol = symbolFor(ws);
        m.base = m.symbol.section('/', 0, 0);
        m.quote = m.symbol.section('/', 1, 1);
        m.decimals = p.value("pair_decimals").toInt(2);
        m_markets.insert(m.key, m);
        m_decimals.insert(m.symbol, m.decimals);
    }
    m_marketsError.clear();
    publishMarkets();
}

void MarketFeed::handleTickers(const QByteArray &json) {
    const QJsonObject result = QJsonDocument::fromJson(json).object().value("result").toObject();
    for (auto it = result.begin(); it != result.end(); ++it) {
        auto m = m_markets.find(it.key());
        if (m == m_markets.end())
            continue;
        const QJsonObject t = it.value().toObject();
        m->last = number(t.value("c").toArray().at(0));
        m->open = number(t.value("o"));
        m->volume = number(t.value("v").toArray().at(1));
    }
    publishMarkets();
}

void MarketFeed::refreshTickers() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_markets.isEmpty() || now - m_tickersAt < 20000)
        return;
    m_tickersAt = now;
    get("Ticker", [this](const QByteArray &body, const QString &error) {
        if (error.isEmpty())
            handleTickers(body);
    });
}

void MarketFeed::publishMarkets() {
    QList<Market> list = m_markets.values();
    // Busiest first, by what traded today in the quote currency.
    std::sort(list.begin(), list.end(), [](const Market &a, const Market &b) {
        const double va = valid(a.last) ? a.volume * a.last : 0, vb = valid(b.last) ? b.volume * b.last : 0;
        return va != vb ? va > vb : a.symbol < b.symbol;
    });
    m_marketList.clear();
    for (const Market &m : list) {
        const double change = valid(m.last) && m.open > 0 ? 100 * (m.last - m.open) / m.open : NaN;
        m_marketList << QVariantMap{{"symbol", m.symbol},
                                    {"base", m.base},
                                    {"quote", m.quote},
                                    {"decimals", m.decimals},
                                    {"last", valid(m.last) ? QVariant(m.last) : QVariant()},
                                    {"change", valid(change) ? QVariant(change) : QVariant()},
                                    {"volume", valid(m.last) ? QVariant(m.volume * m.last) : QVariant()}};
    }
    emit marketsChanged();
}
