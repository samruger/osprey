#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

// The desks and settings, kept in ~/.config/osprey/desks.json, and the
// indicator catalog the indicator panel lists.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList desks READ desks CONSTANT)
    Q_PROPERTY(QVariantMap settings READ settings CONSTANT)
    Q_PROPERTY(QVariantList catalog READ catalog CONSTANT)
    Q_PROPERTY(QString saveError READ saveError NOTIFY saveErrorChanged)

public:
    // Tests pass their own file.
    explicit Backend(const QString &path = {}, QObject *parent = nullptr);
    ~Backend() override;

    QVariantList desks() const { return m_desks; }
    QVariantMap settings() const { return m_settings; }
    QVariantList catalog() const;
    QString saveError() const { return m_saveError; }

    // Saves a moment later, so a burst of changes is written once.
    Q_INVOKABLE void save(const QVariantList &desks, const QVariantMap &settings);
    Q_INVOKABLE bool flush();

    static QVariantList defaultDesks();

signals:
    void saveErrorChanged();

private:
    QString m_path;
    QVariantList m_desks;
    QVariantMap m_settings;
    QByteArray m_pending;
    QTimer m_timer;
    QString m_saveError;
};
