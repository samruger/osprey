#pragma once

#include <QColor>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

class Theme;

// The chart's colors. The window's chrome takes the same ones, so a whole
// desk changes look together.
struct Scheme {
    QString name;
    bool light = false;
    QColor bg, panel, border, grid, text, dim, accent, up, down;
    QVector<QColor> palette; // eight line colors for indicators

    QColor slot(int index) const;
};

// The list of schemes and the one in use. "Omarchy" is built from the desktop
// theme and follows it live.
class Schemes : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names CONSTANT)
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY changed)
    Q_PROPERTY(QVariantMap ui READ ui NOTIFY changed)
    Q_PROPERTY(QVariantList swatches READ swatches NOTIFY changed)

public:
    explicit Schemes(Theme *theme = nullptr, QObject *parent = nullptr);
    ~Schemes() override;

    static Schemes *instance();

    QStringList names() const;
    QString current() const { return m_current; }
    void setCurrent(const QString &name);
    const Scheme &scheme() const { return m_active; }
    Q_INVOKABLE QVariantMap preview(const QString &name) const;
    QVariantMap ui() const;
    QVariantList swatches() const;

    static QVector<Scheme> builtIn();

signals:
    void changed();

private:
    Scheme fromTheme() const;
    void rebuild();

    Theme *m_theme;
    QString m_current = "Omarchy";
    Scheme m_active;
    QVector<Scheme> m_schemes;
};
