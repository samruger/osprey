// osprey — a desk of live market charts and indicators. View only: it never trades.

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include <QDateTime>
#include <QtQml>
#include <cstdio>

#include "assistant.h"
#include "backend.h"
#include "chartview.h"
#include "feed.h"
#include "schemes.h"
#include "theme.h"
#include "translator.h"

// `osprey probe BTC/USD 60` loads a market's history, waits for a live
// candle, and prints both: a check of the feed with no window.
static int probe(QGuiApplication &app, const QString &symbol, int interval) {
    MarketFeed feed;
    Series *series = feed.acquire(symbol, interval);
    int updates = 0;
    QObject::connect(series, &Series::changed, &app, [&] {
        if (!series->error.isEmpty()) {
            std::fprintf(stderr, "error: %s\n", qPrintable(series->error));
            app.exit(1);
            return;
        }
        const Bar &b = series->bars.last();
        std::printf("%s %s: %lld candles, last %s  O %g H %g L %g C %g V %g\n", ++updates == 1 ? "history" : "live",
                    qPrintable(symbol), qlonglong(series->bars.size()),
                    qPrintable(QDateTime::fromSecsSinceEpoch(b.time).toString(Qt::ISODate)), b.open, b.high, b.low,
                    b.close, b.volume);
        std::fflush(stdout);
        if (updates >= 3)
            app.exit(0);
    });
    QTimer::singleShot(30000, &app, [&] {
        std::fprintf(stderr, "no live candle within 30 s (feed: %s)\n", qPrintable(feed.state()));
        app.exit(updates > 0 ? 0 : 1);
    });
    return app.exec();
}

int main(int argc, char *argv[]) {
    const bool probing = argc >= 2 && qstrcmp(argv[1], "probe") == 0;
    if (probing)
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (probing)
        return probe(app, argc >= 3 ? QString(argv[2]) : QString("BTC/USD"), argc >= 4 ? atoi(argv[3]) : 1);
    app.setApplicationName("osprey");
    app.setApplicationVersion("0.1.0");

    // The window's Wayland app_id. It is deliberately not "osprey": Omarchy's
    // title bars show a launcher's Name in place of the window title for any
    // window a .desktop entry claims, and the title here names the focused
    // chart. An icon of this name is installed so bars still find the icon.
    // The compiled-in copy covers a run from build/, and needs qt6-svg's
    // icon engine.
    app.setDesktopFileName("osprey-charts");
    app.setWindowIcon(QIcon::fromTheme("osprey", QIcon(":/osprey.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    Drawings drawings(Drawings::defaultPath());
    Schemes schemes(&theme);
    MarketFeed feed;
    Assistant claude;
    if (const QString saved = backend.settings().value("scheme").toString(); !saved.isEmpty())
        schemes.setCurrent(saved);
    qmlRegisterType<ChartView>("Osprey", 1, 0, "ChartView");

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("schemes", &schemes);
    engine.rootContext()->setContextProperty("feed", &feed);
    engine.rootContext()->setContextProperty("claude", &claude);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
