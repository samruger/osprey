#include "drawings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
Drawings *g_instance = nullptr;
const QStringList kTypes{"trend", "ray", "hline", "vline", "rect", "fib"};
} // namespace

Drawings::Drawings(const QString &path, QObject *parent) : QObject(parent), m_path(path) {
    g_instance = this;
    m_timer.setSingleShot(true);
    m_timer.setInterval(600);
    connect(&m_timer, &QTimer::timeout, this, &Drawings::flush);
    load();
}

Drawings::~Drawings() {
    flush();
    if (g_instance == this)
        g_instance = nullptr;
}

Drawings *Drawings::instance() {
    if (!g_instance)
        g_instance = new Drawings();
    return g_instance;
}

QString Drawings::defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/osprey/drawings.json";
}

const Drawing *Drawings::find(const QString &symbol, int id) const {
    auto it = m_bySymbol.constFind(symbol);
    if (it == m_bySymbol.constEnd())
        return nullptr;
    for (const Drawing &d : *it)
        if (d.id == id)
            return &d;
    return nullptr;
}

int Drawings::add(const QString &symbol, Drawing drawing) {
    drawing.id = m_nextId++;
    m_bySymbol[symbol].append(drawing);
    scheduleSave();
    emit changed(symbol);
    return drawing.id;
}

void Drawings::update(const QString &symbol, const Drawing &drawing) {
    for (Drawing &d : m_bySymbol[symbol])
        if (d.id == drawing.id) {
            d = drawing;
            scheduleSave();
            emit changed(symbol);
            return;
        }
}

bool Drawings::remove(const QString &symbol, int id) {
    auto it = m_bySymbol.find(symbol);
    if (it == m_bySymbol.end())
        return false;
    const auto n = it->removeIf([id](const Drawing &d) { return d.id == id; });
    if (it->isEmpty())
        m_bySymbol.erase(it);
    if (n) {
        scheduleSave();
        emit changed(symbol);
    }
    return n > 0;
}

void Drawings::clear(const QString &symbol) {
    if (m_bySymbol.remove(symbol)) {
        scheduleSave();
        emit changed(symbol);
    }
}

void Drawings::load() {
    if (m_path.isEmpty())
        return;
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject markets = QJsonDocument::fromJson(file.readAll()).object().value("markets").toObject();
    for (auto it = markets.begin(); it != markets.end(); ++it) {
        for (const QJsonValue &v : it.value().toArray()) {
            const QJsonObject o = v.toObject();
            Drawing d;
            d.type = o.value("type").toString();
            if (!kTypes.contains(d.type))
                continue;
            d.id = m_nextId++;
            d.t1 = o.value("t1").toDouble(), d.p1 = o.value("p1").toDouble();
            d.t2 = o.value("t2").toDouble(), d.p2 = o.value("p2").toDouble();
            m_bySymbol[it.key()].append(d);
        }
    }
}

void Drawings::scheduleSave() {
    if (m_path.isEmpty())
        return;
    m_dirty = true;
    m_timer.start();
}

bool Drawings::flush() {
    m_timer.stop();
    if (!m_dirty || m_path.isEmpty())
        return true;
    QJsonObject markets;
    for (auto it = m_bySymbol.cbegin(); it != m_bySymbol.cend(); ++it) {
        QJsonArray list;
        for (const Drawing &d : *it)
            list.append(QJsonObject{{"type", d.type}, {"t1", d.t1}, {"p1", d.p1}, {"t2", d.t2}, {"p2", d.p2}});
        markets.insert(it.key(), list);
    }
    const QByteArray data = QJsonDocument(QJsonObject{{"version", 1}, {"markets", markets}}).toJson();
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    file.setDirectWriteFallback(false);
    const bool ok = file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
    if (ok)
        m_dirty = false;
    return ok;
}
