#pragma once

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVector>

// A line, box or Fibonacci set drawn on a market. Its points are a time
// (seconds) and a price, so it stays put across zoom, scroll and timeframes.
struct Drawing {
    int id = 0;
    QString type; // trend, ray, hline, vline, rect, fib
    double t1 = 0, p1 = 0, t2 = 0, p2 = 0;
};

// Every drawing, by market: one drawn on BTC/USD shows on each BTC/USD chart.
// Saved to drawings.json next to the desks, a moment after each change. With
// no file (the tests, or before main() makes one) it only keeps them in memory.
class Drawings : public QObject {
    Q_OBJECT

public:
    explicit Drawings(const QString &path = {}, QObject *parent = nullptr);
    ~Drawings() override;

    static Drawings *instance();
    static QString defaultPath();

    QVector<Drawing> on(const QString &symbol) const { return m_bySymbol.value(symbol); }
    const Drawing *find(const QString &symbol, int id) const;
    int add(const QString &symbol, Drawing drawing);
    void update(const QString &symbol, const Drawing &drawing);
    bool remove(const QString &symbol, int id);
    Q_INVOKABLE int count(const QString &symbol) const { return m_bySymbol.value(symbol).size(); }
    Q_INVOKABLE void clear(const QString &symbol);
    bool flush();

signals:
    void changed(const QString &symbol);

private:
    void load();
    void scheduleSave();

    QString m_path;
    QHash<QString, QVector<Drawing>> m_bySymbol;
    int m_nextId = 1;
    QTimer m_timer;
    bool m_dirty = false;
};
