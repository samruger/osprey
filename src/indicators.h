#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <cmath>
#include <limits>

// One candle. Times are Unix seconds at the candle's open.
struct Bar {
    qint64 time = 0;
    double open = 0, high = 0, low = 0, close = 0, volume = 0;
};
using Bars = QVector<Bar>;

// A computed line, one value per bar; NaN where it has no value yet.
using Line = QVector<double>;
inline constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
inline bool valid(double v) { return !std::isnan(v); }

namespace ind {

// How an output is drawn.
enum class Style {
    Line,      // a connected line, broken where it has no value
    Histogram, // columns from zero, up color above it and down color below
    Momentum,  // columns from zero, colored by whether they rose or fell
    Volume,    // columns from zero, colored by their candle
    Dots,      // a dot per bar (Parabolic SAR)
    Connect,   // straight lines between the points that have a value (ZigZag)
};

// The color an output takes unless the user picked one: a slot in the
// scheme's palette, or the scheme's up, down, or dim text color.
enum Slot { Up = -1, Down = -2, Dim = -3 };

struct Param {
    QString label;
    double value, min, max, step;
};

struct Output {
    QString name;
    Style style = Style::Line;
    int slot = 0;
    double width = 1.5;
};

struct Def {
    QString id;       // stable key saved in the desks file
    QString name;     // full name
    QString shortName;// what the legend shows
    QString group;    // Moving averages, Bands & channels, Trend, Momentum, Volatility, Volume
    bool overlay = false;
    QVector<Param> params;
    QVector<Output> outputs;
    QVector<double> levels;     // dashed guide lines (70/30 on RSI)
    double fixedMin = NaN, fixedMax = NaN;
    int fillA = -1, fillB = -1; // shade between two outputs
    bool cloud = false;         // shade up color where A is over B, down color otherwise
};

// What a computation needs besides the bars.
struct Context {
    int intervalMinutes = 60;
};

struct Result {
    QVector<Line> lines;
    QVector<int> shifts; // bars to draw each line ahead (+) or behind (−)
};

const QVector<Def> &all();
const Def *find(const QString &id);

// Computes an indicator with these parameter values; missing values take the
// defaults. Each line has one value per bar.
Result compute(const QString &id, const Bars &bars, QVector<double> params, const Context &context = {});

// Building blocks, public for the tests.
Line closes(const Bars &bars);
Line sma(const Line &s, int n);
Line ema(const Line &s, int n);
Line rma(const Line &s, int n);
Line wma(const Line &s, int n);
Line stdev(const Line &s, int n);
Line highest(const Line &s, int n);
Line lowest(const Line &s, int n);
Line trueRange(const Bars &bars);

// Heikin Ashi candles from ordinary ones.
Bars heikinAshi(const Bars &bars);

} // namespace ind
