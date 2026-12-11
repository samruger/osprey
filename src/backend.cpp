#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include "indicators.h"

namespace {

QVariantMap indicator(const QString &id, QVariantList params = {}) {
    return {{"id", id}, {"params", params}, {"colors", QVariantList()}, {"hidden", false}};
}

QVariantMap chart(const QString &symbol, int interval, QVariantList indicators = {}, const QString &type = "candles") {
    return {{"symbol", symbol}, {"interval", interval}, {"type", type}, {"indicators", indicators},
            {"log", false},     {"volume", true}};
}

} // namespace

Backend::Backend(const QString &path, QObject *parent) : QObject(parent), m_path(path) {
    if (m_path.isEmpty())
        m_path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/osprey/desks.json";
    m_timer.setSingleShot(true);
    m_timer.setInterval(600);
    connect(&m_timer, &QTimer::timeout, this, &Backend::flush);

    QFile file(m_path);
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        m_desks = root.value("desks").toArray().toVariantList();
        m_settings = root.value("settings").toObject().toVariantMap();
    }
    if (m_desks.isEmpty())
        m_desks = defaultDesks();
}

Backend::~Backend() { flush(); }

QVariantList Backend::defaultDesks() {
    const QVariantList trend{indicator("ema", {20}), indicator("ema", {50}), indicator("rsi")};
    return {
        QVariantMap{{"name", "Majors"},
                    {"layout", "2x2"},
                    {"charts", QVariantList{chart("BTC/USD", 60, trend), chart("ETH/USD", 60, trend),
                                            chart("SOL/USD", 60, trend), chart("XRP/USD", 60, trend)}}},
        QVariantMap{{"name", "Bitcoin"},
                    {"layout", "1+2"},
                    {"charts", QVariantList{chart("BTC/USD", 1440, {indicator("ichimoku"), indicator("macd")}),
                                            chart("BTC/USD", 240, {indicator("bb"), indicator("stochrsi")}),
                                            chart("BTC/USD", 15, {indicator("vwap"), indicator("supertrend")})}}},
        QVariantMap{{"name", "Scan"},
                    {"layout", "3x3"},
                    {"charts", QVariantList{chart("BTC/USD", 60), chart("ETH/USD", 60), chart("SOL/USD", 60),
                                            chart("XRP/USD", 60), chart("DOGE/USD", 60), chart("ADA/USD", 60),
                                            chart("LINK/USD", 60), chart("AVAX/USD", 60), chart("LTC/USD", 60)}}},
    };
}

QVariantList Backend::catalog() const {
    QVariantList list;
    for (const ind::Def &d : ind::all()) {
        QVariantList params, outputs;
        for (const ind::Param &p : d.params)
            params << QVariantMap{{"label", p.label}, {"value", p.value}, {"min", p.min}, {"max", p.max},
                                  {"step", p.step}};
        for (const ind::Output &o : d.outputs)
            outputs << QVariantMap{{"name", o.name}, {"slot", o.slot}};
        list << QVariantMap{{"id", d.id},          {"name", d.name},       {"shortName", d.shortName},
                            {"group", d.group},    {"overlay", d.overlay}, {"params", params},
                            {"outputs", outputs}};
    }
    return list;
}

void Backend::save(const QVariantList &desks, const QVariantMap &settings) {
    m_desks = desks;
    m_settings = settings;
    const QJsonObject root{{"version", 1},
                           {"desks", QJsonArray::fromVariantList(desks)},
                           {"settings", QJsonObject::fromVariantMap(settings)}};
    m_pending = QJsonDocument(root).toJson(QJsonDocument::Indented);
    m_timer.start();
}

bool Backend::flush() {
    m_timer.stop();
    if (m_pending.isEmpty())
        return true;
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    file.setDirectWriteFallback(false);
    const bool ok = file.open(QIODevice::WriteOnly) && file.write(m_pending) == m_pending.size() && file.commit();
    const QString error = ok ? QString() : tr("Couldn't save the desks: %1").arg(file.errorString());
    if (ok)
        m_pending.clear();
    if (error != m_saveError) {
        m_saveError = error;
        emit saveErrorChanged();
    }
    return ok;
}
