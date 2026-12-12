#pragma once

#include <limits>
#include <QColor>
#include <QFont>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVariantList>

#include "feed.h"
#include "indicators.h"

class QPainter;
struct Scheme;

// One chart: a market at a timeframe, with its indicators. Painted in C++
// with QPainter, since a few hundred candles a frame is what it does best.
class ChartView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString symbol READ symbol WRITE setSymbol NOTIFY symbolChanged)
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)
    Q_PROPERTY(QString chartType READ chartType WRITE setChartType NOTIFY chartTypeChanged)
    Q_PROPERTY(QVariantList indicators READ indicators WRITE setIndicators NOTIFY indicatorsChanged)
    Q_PROPERTY(bool logScale READ logScale WRITE setLogScale NOTIFY optionsChanged)
    Q_PROPERTY(bool showVolume READ showVolume WRITE setShowVolume NOTIFY optionsChanged)
    Q_PROPERTY(bool showGrid READ showGrid WRITE setShowGrid NOTIFY optionsChanged)
    Q_PROPERTY(bool showCountdown READ showCountdown WRITE setShowCountdown NOTIFY optionsChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY optionsChanged)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(double lastPrice READ lastPrice NOTIFY dataChanged)
    // The close of the newest finished candle: changes once a candle, not
    // with every trade, so a window title can show it cheaply.
    Q_PROPERTY(double closedPrice READ closedPrice NOTIFY closedPriceChanged)
    Q_PROPERTY(double change READ change NOTIFY dataChanged)
    Q_PROPERTY(int decimals READ decimals NOTIFY dataChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY dataChanged)
    Q_PROPERTY(QString error READ error NOTIFY dataChanged)
    // The time left in the forming candle, drawn by QML over the price label:
    // ticking it every second then costs a text update, not a whole chart.
    Q_PROPERTY(QString countdownText READ countdownText NOTIFY countdownChanged)
    Q_PROPERTY(QPointF countdownPos READ countdownPos NOTIFY countdownChanged)
    Q_PROPERTY(QColor countdownColor READ countdownColor NOTIFY countdownChanged)

public:
    explicit ChartView(QQuickItem *parent = nullptr);
    ~ChartView() override;

    QString symbol() const { return m_symbol; }
    void setSymbol(const QString &symbol);
    int interval() const { return m_interval; }
    void setInterval(int interval);
    QString chartType() const { return m_chartType; }
    void setChartType(const QString &type);
    QVariantList indicators() const { return m_indicators; }
    void setIndicators(const QVariantList &list);
    bool logScale() const { return m_log; }
    void setLogScale(bool on);
    bool showVolume() const { return m_volume; }
    void setShowVolume(bool on);
    bool showGrid() const { return m_grid; }
    void setShowGrid(bool on);
    bool showCountdown() const { return m_countdown; }
    void setShowCountdown(bool on);
    int fontSize() const { return m_fontSize; }
    void setFontSize(int size);
    bool live() const { return m_live; }
    void setLive(bool on);

    double lastPrice() const;
    double closedPrice() const { return m_closedPrice; }
    double change() const;
    int decimals() const;
    bool loading() const { return m_series && m_series->loading; }
    QString error() const { return m_series ? m_series->error : QString(); }
    QString countdownText() const { return m_countdownText; }
    QPointF countdownPos() const { return m_countdownPos; }
    QColor countdownColor() const { return m_countdownColor; }

    Q_INVOKABLE void resetView();
    Q_INVOKABLE void zoom(double factor);
    Q_INVOKABLE void pan(double bars);
    Q_INVOKABLE QString formatPrice(double value) const;

    // For the tests: the bars a chart shows without a network.
    void setBarsForTest(const Bars &bars);

    void paint(QPainter *painter) override;

signals:
    void symbolChanged();
    void intervalChanged();
    void chartTypeChanged();
    void indicatorsChanged();
    void optionsChanged();
    void liveChanged();
    void dataChanged();
    void closedPriceChanged();
    void countdownChanged();
    void activated();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    struct Computed {
        const ind::Def *def = nullptr;
        ind::Result result;
        QVector<QColor> colors;
        QVector<double> params;
        bool hidden = false;
    };
    struct Pane {
        QRectF rect;
        double min = 0, max = 1;
        bool log = false;
        double y(double v) const;
        double value(double y) const;
    };
    enum class Zone { Plot, PriceAxis, TimeAxis };

    void tick();
    void attach();
    void detach();
    void seriesChanged();
    void recompute();
    void rebuildIndicators();
    Zone zoneAt(const QPointF &p) const;
    double rightIndex() const;
    double xFor(double index) const;
    double indexAt(double x) const;
    QString formatValue(double v) const;
    QString formatTime(qint64 t, bool full) const;
    void layoutPanes(QVector<Pane> &panes) const;
    void drawCandles(QPainter *p, const Pane &pane, const Scheme &s, int from, int to);
    void drawLine(QPainter *p, const Pane &pane, const Line &line, int shift, int from, int to, const QColor &c,
                  double width, ind::Style style, const Scheme &s);
    void drawFill(QPainter *p, const Pane &pane, const Computed &c, int from, int to, const Scheme &s);

    QString m_symbol;
    int m_interval = 60;
    QString m_chartType = "candles";
    QVariantList m_indicators;
    bool m_log = false, m_volume = true, m_grid = true, m_countdown = true, m_live = true;
    int m_fontSize = 11;

    QPointer<Series> m_series;
    Bars m_testBars;
    double m_closedPrice = std::numeric_limits<double>::quiet_NaN();
    Bars m_shown; // what is drawn: the candles, or their Heikin Ashi form
    QVector<Computed> m_computed;
    qsizetype m_lastCount = 0;
    QTimer m_throttle;
    QTimer m_clock;

    // The view: pixels per bar, how far back from the newest bar the right
    // edge is, and the price range when it isn't fitted to the bars.
    double m_barSpace = 8;
    double m_scroll = 0;
    bool m_autoScale = true;
    double m_min = 0, m_max = 1;
    double m_plotWidth = 0;
    double m_axisWidth = 70;

    bool m_hover = false;
    QPointF m_mouse;
    Zone m_dragZone = Zone::Plot;
    QPointF m_dragFrom;
    double m_dragScroll = 0, m_dragSpace = 8, m_dragMin = 0, m_dragMax = 1;
    bool m_dragging = false;
    QRectF m_mainRect;
    QString m_countdownText;
    QPointF m_countdownPos{-1, -1};
    QColor m_countdownColor;
};
