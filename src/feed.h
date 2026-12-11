#pragma once

#include <QHash>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QTimer>
#include <QVariantList>
#include <QWebSocket>
#include <functional>

#include "indicators.h"

// One market at one timeframe. Every chart showing it shares the one copy.
class Series : public QObject {
    Q_OBJECT

public:
    Series(const QString &symbol, int interval, QObject *parent = nullptr)
        : QObject(parent), symbol(symbol), interval(interval) {}

    const QString symbol;
    const int interval; // minutes
    Bars bars;
    bool loading = true;
    QString error;
    int refs = 0;
    QTimer *expiry = nullptr;

    // Puts a candle in place: a new one is appended, the forming one replaced.
    static bool merge(Bars &bars, const Bar &bar);

signals:
    void changed();
};

// Kraken's public market data: the list of markets with their prices,
// candle history over REST, and live candles over one WebSocket. Read only:
// no keys, no account, no orders.
class MarketFeed : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList markets READ markets NOTIFY marketsChanged)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString marketsError READ marketsError NOTIFY marketsChanged)
    Q_PROPERTY(QVariantList intervals READ intervals CONSTANT)

public:
    // Tests pass network = false to feed it by hand.
    explicit MarketFeed(QObject *parent = nullptr, bool network = true);
    ~MarketFeed() override;

    static MarketFeed *instance();
    // The feed if there is one, without making one.
    static MarketFeed *existing();

    Series *acquire(const QString &symbol, int interval);
    void release(Series *series);

    QVariantList markets() const { return m_marketList; }
    QString state() const { return m_state; }
    QString marketsError() const { return m_marketsError; }
    QVariantList intervals() const;
    int decimals(const QString &symbol) const { return m_decimals.value(symbol, -1); }

    Q_INVOKABLE void refreshTickers();
    Q_INVOKABLE QString intervalLabel(int minutes) const { return label(minutes); }
    static QString label(int minutes);

    // Parsers, public for the tests.
    static Bars parseOhlc(const QByteArray &json, QString *error = nullptr);
    static QString symbolFor(const QString &wsname);
    void handleSocketMessage(const QString &message);
    void handlePairs(const QByteArray &json);
    void handleTickers(const QByteArray &json);

signals:
    void marketsChanged();
    void stateChanged();

private:
    struct Market {
        QString symbol, key, base, quote;
        int decimals = 2;
        double last = NaN, open = NaN, volume = 0;
    };

    static QString keyFor(const QString &symbol, int interval) { return symbol + '@' + QString::number(interval); }
    void get(const QString &path, std::function<void(const QByteArray &, const QString &)> done);
    void pump();
    void load(Series *series);
    void subscribe(Series *series, bool on);
    void connectSocket();
    void setState(const QString &state);
    void publishMarkets();

    bool m_network;
    QNetworkAccessManager m_net;
    QWebSocket m_socket;
    QTimer m_reconnect;
    QTimer m_gate;
    int m_backoff = 1000;
    struct Request {
        QString path;
        std::function<void(const QByteArray &, const QString &)> done;
    };
    QQueue<Request> m_queue;
    QHash<QString, Series *> m_series;
    QHash<QString, Market> m_markets; // by Kraken's pair key
    QHash<QString, int> m_decimals;   // by symbol
    QVariantList m_marketList;
    QString m_marketsError;
    QString m_state = "offline";
    qint64 m_tickersAt = 0;
};
