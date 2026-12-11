#include "indicators.h"

#include <QHash>
#include <algorithm>

namespace ind {

namespace {

Line blank(qsizetype n) { return Line(n, NaN); }

Line hl2(const Bars &b) {
    Line r(b.size());
    for (qsizetype i = 0; i < b.size(); ++i)
        r[i] = (b[i].high + b[i].low) / 2;
    return r;
}

Line hlc3(const Bars &b) {
    Line r(b.size());
    for (qsizetype i = 0; i < b.size(); ++i)
        r[i] = (b[i].high + b[i].low + b[i].close) / 3;
    return r;
}

Line field(const Bars &b, double Bar::*member) {
    Line r(b.size());
    for (qsizetype i = 0; i < b.size(); ++i)
        r[i] = b[i].*member;
    return r;
}

Line sub(const Line &a, const Line &b) {
    Line r(a.size());
    for (qsizetype i = 0; i < a.size(); ++i)
        r[i] = a[i] - b[i];
    return r;
}

Line sum(const Line &s, int n) {
    Line r = blank(s.size());
    for (qsizetype i = n - 1; i < s.size(); ++i) {
        double total = 0;
        bool ok = true;
        for (qsizetype j = i - n + 1; j <= i && ok; ++j) {
            ok = valid(s[j]);
            total += s[j];
        }
        if (ok)
            r[i] = total;
    }
    return r;
}

// Seeds an exponential average with the simple average of its first n
// values, then carries it with alpha; a gap leaves the output empty there.
Line smoothed(const Line &s, int n, double alpha) {
    Line r = blank(s.size());
    double value = NaN;
    int run = 0;
    double seed = 0;
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (!valid(s[i])) {
            if (!valid(value)) {
                run = 0;
                seed = 0;
            }
            continue;
        }
        if (!valid(value)) {
            seed += s[i];
            if (++run == n) {
                value = seed / n;
                r[i] = value;
            }
            continue;
        }
        value = alpha * s[i] + (1 - alpha) * value;
        r[i] = value;
    }
    return r;
}

int whole(double v) { return std::max(1, int(std::lround(v))); }

Line linreg(const Line &s, int n) {
    Line r = blank(s.size());
    const double xMean = (n - 1) / 2.0;
    double xx = 0;
    for (int k = 0; k < n; ++k)
        xx += (k - xMean) * (k - xMean);
    for (qsizetype i = n - 1; i < s.size(); ++i) {
        double yMean = 0;
        bool ok = true;
        for (int k = 0; k < n && ok; ++k) {
            ok = valid(s[i - n + 1 + k]);
            yMean += s[i - n + 1 + k];
        }
        if (!ok)
            continue;
        yMean /= n;
        double xy = 0;
        for (int k = 0; k < n; ++k)
            xy += (k - xMean) * (s[i - n + 1 + k] - yMean);
        const double slope = xx > 0 ? xy / xx : 0;
        r[i] = yMean + slope * (n - 1 - xMean);
    }
    return r;
}

Line atr(const Bars &b, int n) { return rma(trueRange(b), n); }

Line rsi(const Line &s, int n) {
    Line up = blank(s.size()), down = blank(s.size());
    for (qsizetype i = 1; i < s.size(); ++i) {
        const double d = s[i] - s[i - 1];
        if (valid(d)) {
            up[i] = std::max(d, 0.0);
            down[i] = std::max(-d, 0.0);
        }
    }
    const Line u = rma(up, n), d = rma(down, n);
    Line r = blank(s.size());
    for (qsizetype i = 0; i < s.size(); ++i)
        if (valid(u[i]) && valid(d[i]))
            r[i] = d[i] == 0 ? 100 : u[i] == 0 ? 0 : 100 - 100 / (1 + u[i] / d[i]);
    return r;
}

Line stochastic(const Line &src, const Line &hi, const Line &lo, int n) {
    const Line hh = highest(hi, n), ll = lowest(lo, n);
    Line r = blank(src.size());
    for (qsizetype i = 0; i < src.size(); ++i)
        if (valid(hh[i]) && valid(ll[i]) && valid(src[i]))
            r[i] = hh[i] > ll[i] ? 100 * (src[i] - ll[i]) / (hh[i] - ll[i]) : 50;
    return r;
}

Line roc(const Line &s, int n) {
    Line r = blank(s.size());
    for (qsizetype i = n; i < s.size(); ++i)
        if (s[i - n] != 0)
            r[i] = 100 * (s[i] - s[i - n]) / s[i - n];
    return r;
}

Line accumulationDistribution(const Bars &b) {
    Line r(b.size());
    double total = 0;
    for (qsizetype i = 0; i < b.size(); ++i) {
        const double range = b[i].high - b[i].low;
        if (range > 0)
            total += ((b[i].close - b[i].low) - (b[i].high - b[i].close)) / range * b[i].volume;
        r[i] = total;
    }
    return r;
}

Param p(const QString &label, double value, double min = 1, double max = 500, double step = 1) {
    return {label, value, min, max, step};
}

Output out(const QString &name, int slot, Style style = Style::Line, double width = 1.5) {
    return {name, style, slot, width};
}

Def overlay(const QString &id, const QString &name, const QString &shortName, const QString &group,
            QVector<Param> params, QVector<Output> outputs) {
    Def d;
    d.id = id;
    d.name = name;
    d.shortName = shortName;
    d.group = group;
    d.overlay = true;
    d.params = params;
    d.outputs = outputs;
    return d;
}

Def pane(const QString &id, const QString &name, const QString &shortName, const QString &group,
         QVector<Param> params, QVector<Output> outputs, QVector<double> levels = {}, double min = NaN,
         double max = NaN) {
    Def d = overlay(id, name, shortName, group, params, outputs);
    d.overlay = false;
    d.levels = levels;
    d.fixedMin = min;
    d.fixedMax = max;
    return d;
}

QVector<Def> build() {
    const QString ma = "Moving averages", bands = "Bands & channels", trend = "Trend", mom = "Momentum",
                  vol = "Volatility", volume = "Volume";
    QVector<Def> d;
    // Moving averages, drawn over the price.
    d << overlay("sma", "Simple Moving Average", "SMA", ma, {p("Length", 20)}, {out("SMA", 0)});
    d << overlay("ema", "Exponential Moving Average", "EMA", ma, {p("Length", 20)}, {out("EMA", 1)});
    d << overlay("wma", "Weighted Moving Average", "WMA", ma, {p("Length", 20)}, {out("WMA", 2)});
    d << overlay("hma", "Hull Moving Average", "HMA", ma, {p("Length", 21, 2)}, {out("HMA", 3)});
    d << overlay("dema", "Double Exponential MA", "DEMA", ma, {p("Length", 20)}, {out("DEMA", 4)});
    d << overlay("tema", "Triple Exponential MA", "TEMA", ma, {p("Length", 20)}, {out("TEMA", 5)});
    d << overlay("smma", "Smoothed Moving Average (RMA)", "SMMA", ma, {p("Length", 20)}, {out("SMMA", 6)});
    d << overlay("vwma", "Volume Weighted MA", "VWMA", ma, {p("Length", 20)}, {out("VWMA", 7)});
    d << overlay("alma", "Arnaud Legoux MA", "ALMA", ma,
                 {p("Length", 9), p("Offset", 0.85, 0, 1, 0.05), p("Sigma", 6, 0.5, 20, 0.5)}, {out("ALMA", 0)});
    d << overlay("kama", "Kaufman Adaptive MA", "KAMA", ma, {p("Length", 10), p("Fast", 2), p("Slow", 30)},
                 {out("KAMA", 1)});
    d << overlay("lsma", "Least Squares MA", "LSMA", ma, {p("Length", 25, 2)}, {out("LSMA", 2)});
    d << overlay("mcginley", "McGinley Dynamic", "MD", ma, {p("Length", 14)}, {out("MD", 3)});
    d << overlay("ribbon", "Moving Average Ribbon", "Ribbon", ma,
                 {p("Fast", 20), p("Second", 50), p("Third", 100), p("Slow", 200)},
                 {out("MA 1", 1), out("MA 2", 4), out("MA 3", 3), out("MA 4", 2)});
    d << overlay("vwap", "Volume Weighted Average Price", "VWAP", ma, {}, {out("VWAP", 2, Style::Line, 2)});

    // Bands and channels.
    Def bb = overlay("bb", "Bollinger Bands", "BB", bands, {p("Length", 20), p("Deviations", 2, 0.1, 10, 0.1)},
                     {out("Upper", 0), out("Basis", 1), out("Lower", 0)});
    bb.fillA = 0, bb.fillB = 2;
    d << bb;
    Def kc = overlay("kc", "Keltner Channels", "KC", bands,
                     {p("Length", 20), p("Multiplier", 2, 0.1, 10, 0.1), p("ATR length", 10)},
                     {out("Upper", 3), out("Basis", 1), out("Lower", 3)});
    kc.fillA = 0, kc.fillB = 2;
    d << kc;
    Def dc = overlay("dc", "Donchian Channels", "DC", bands, {p("Length", 20)},
                     {out("Upper", 2), out("Basis", 1), out("Lower", 2)});
    dc.fillA = 0, dc.fillB = 2;
    d << dc;
    Def env = overlay("env", "Envelopes", "ENV", bands, {p("Length", 20), p("Percent", 2.5, 0.1, 50, 0.1)},
                      {out("Upper", 4), out("Basis", 1), out("Lower", 4)});
    env.fillA = 0, env.fillB = 2;
    d << env;
    Def lrc = overlay("lrc", "Linear Regression Channel", "LRC", bands,
                      {p("Length", 100, 2), p("Deviations", 2, 0.1, 10, 0.1)},
                      {out("Upper", 3), out("Middle", 6), out("Lower", 3)});
    lrc.fillA = 0, lrc.fillB = 2;
    d << lrc;

    // Trend.
    Def ichi = overlay("ichimoku", "Ichimoku Cloud", "Ichimoku", trend,
                       {p("Conversion", 9), p("Base", 26), p("Span B", 52), p("Displacement", 26)},
                       {out("Conversion", 0, Style::Line, 1), out("Base", 5, Style::Line, 1),
                        out("Lagging", 6, Style::Line, 1), out("Span A", Up, Style::Line, 1),
                        out("Span B", Down, Style::Line, 1)});
    ichi.fillA = 3, ichi.fillB = 4, ichi.cloud = true;
    d << ichi;
    d << overlay("psar", "Parabolic SAR", "SAR", trend,
                 {p("Start", 0.02, 0.001, 1, 0.005), p("Increment", 0.02, 0.001, 1, 0.005),
                  p("Maximum", 0.2, 0.01, 1, 0.01)},
                 {out("SAR", 3, Style::Dots, 2)});
    d << overlay("supertrend", "SuperTrend", "ST", trend, {p("ATR length", 10), p("Factor", 3, 0.1, 20, 0.1)},
                 {out("Up trend", Up, Style::Line, 2), out("Down trend", Down, Style::Line, 2)});
    d << overlay("chandelier", "Chandelier Exit", "CE", trend, {p("Length", 22), p("Multiplier", 3, 0.1, 20, 0.1)},
                 {out("Long stop", Up, Style::Line, 1.5), out("Short stop", Down, Style::Line, 1.5)});
    d << overlay("zigzag", "ZigZag", "ZigZag", trend, {p("Deviation %", 5, 0.1, 100, 0.1)},
                 {out("ZigZag", 1, Style::Connect, 2)});
    d << overlay("pivots", "Pivot Points (daily)", "Pivots", trend, {},
                 {out("R3", Down, Style::Line, 1), out("R2", Down, Style::Line, 1), out("R1", Down, Style::Line, 1),
                  out("P", 1, Style::Line, 1), out("S1", Up, Style::Line, 1), out("S2", Up, Style::Line, 1),
                  out("S3", Up, Style::Line, 1)});
    d << pane("adx", "Average Directional Index", "ADX/DMI", trend, {p("Length", 14), p("Smoothing", 14)},
              {out("ADX", 2, Style::Line, 2), out("+DI", Up), out("−DI", Down)}, {25});
    d << pane("aroon", "Aroon", "Aroon", trend, {p("Length", 14)}, {out("Up", Up), out("Down", Down)}, {70, 30},
              0, 100);
    d << pane("vortex", "Vortex Indicator", "VI", trend, {p("Length", 14, 2)},
              {out("VI+", Up), out("VI−", Down)}, {1});
    d << pane("chop", "Choppiness Index", "CHOP", trend, {p("Length", 14, 2)}, {out("CHOP", 3)}, {61.8, 38.2},
              0, 100);
    d << pane("dpo", "Detrended Price Oscillator", "DPO", trend, {p("Length", 21, 2)}, {out("DPO", 0)}, {0});

    // Momentum.
    d << pane("rsi", "Relative Strength Index", "RSI", mom, {p("Length", 14, 2)}, {out("RSI", 2, Style::Line, 1.6)},
              {70, 50, 30}, 0, 100);
    d << pane("macd", "MACD", "MACD", mom, {p("Fast", 12), p("Slow", 26), p("Signal", 9)},
              {out("Histogram", 0, Style::Momentum), out("MACD", 0), out("Signal", 1)}, {0});
    d << pane("stoch", "Stochastic", "Stoch", mom, {p("%K length", 14), p("%K smoothing", 3), p("%D smoothing", 3)},
              {out("%K", 0), out("%D", 1)}, {80, 20}, 0, 100);
    d << pane("stochrsi", "Stochastic RSI", "Stoch RSI", mom,
              {p("RSI length", 14, 2), p("Stoch length", 14), p("K", 3), p("D", 3)}, {out("K", 0), out("D", 1)},
              {80, 20}, 0, 100);
    d << pane("cci", "Commodity Channel Index", "CCI", mom, {p("Length", 20)}, {out("CCI", 3)}, {100, 0, -100});
    d << pane("willr", "Williams %R", "%R", mom, {p("Length", 14)}, {out("%R", 2)}, {-20, -80}, -100, 0);
    d << pane("mom", "Momentum", "MOM", mom, {p("Length", 10)}, {out("MOM", 0)}, {0});
    d << pane("roc", "Rate of Change", "ROC", mom, {p("Length", 9)}, {out("ROC", 3)}, {0});
    d << pane("trix", "TRIX", "TRIX", mom, {p("Length", 18)}, {out("TRIX", 5)}, {0});
    d << pane("ao", "Awesome Oscillator", "AO", mom, {p("Fast", 5), p("Slow", 34)},
              {out("AO", 0, Style::Momentum)}, {0});
    d << pane("uo", "Ultimate Oscillator", "UO", mom, {p("Fast", 7), p("Middle", 14), p("Slow", 28)},
              {out("UO", 2)}, {70, 30}, 0, 100);
    d << pane("tsi", "True Strength Index", "TSI", mom, {p("Long", 25), p("Short", 13), p("Signal", 13)},
              {out("TSI", 0), out("Signal", 5)}, {0});
    d << pane("ppo", "Percentage Price Oscillator", "PPO", mom, {p("Fast", 12), p("Slow", 26), p("Signal", 9)},
              {out("Histogram", 0, Style::Momentum), out("PPO", 0), out("Signal", 1)}, {0});
    d << pane("coppock", "Coppock Curve", "Coppock", mom, {p("WMA length", 10), p("Long ROC", 14), p("Short ROC", 11)},
              {out("Coppock", 0, Style::Histogram)}, {0});
    d << pane("fisher", "Fisher Transform", "Fisher", mom, {p("Length", 9)}, {out("Fisher", 0), out("Trigger", 1)},
              {1.5, 0, -1.5});
    d << pane("elder", "Elder Ray (Bull/Bear Power)", "Elder Ray", mom, {p("Length", 13)},
              {out("Bull power", Up, Style::Histogram), out("Bear power", Down, Style::Line)}, {0});
    d << pane("cmo", "Chande Momentum Oscillator", "CMO", mom, {p("Length", 9)}, {out("CMO", 4)}, {50, 0, -50},
              -100, 100);
    d << pane("crsi", "Connors RSI", "CRSI", mom, {p("RSI length", 3), p("Streak length", 2), p("Rank length", 100)},
              {out("CRSI", 2)}, {90, 10}, 0, 100);

    // Volatility.
    d << pane("atr", "Average True Range", "ATR", vol, {p("Length", 14)}, {out("ATR", 5)});
    d << pane("bbpct", "Bollinger Bands %B", "%B", vol, {p("Length", 20), p("Deviations", 2, 0.1, 10, 0.1)},
              {out("%B", 0)}, {1, 0.5, 0});
    d << pane("bbw", "Bollinger BandWidth", "BBW", vol, {p("Length", 20), p("Deviations", 2, 0.1, 10, 0.1)},
              {out("BBW", 3)});
    d << pane("hv", "Historical Volatility", "HV", vol, {p("Length", 20, 2)}, {out("HV %", 2)});
    d << pane("stdev", "Standard Deviation", "StdDev", vol, {p("Length", 20, 2)}, {out("StdDev", 6)});
    d << pane("mass", "Mass Index", "Mass", vol, {p("Length", 10)}, {out("Mass", 1)}, {27, 26.5});

    // Volume.
    d << pane("volume", "Volume", "Vol", volume, {p("MA length", 20)},
              {out("Volume", 0, Style::Volume), out("MA", 1, Style::Line, 1)});
    d << pane("obv", "On Balance Volume", "OBV", volume, {}, {out("OBV", 0)});
    d << pane("cmf", "Chaikin Money Flow", "CMF", volume, {p("Length", 20)}, {out("CMF", 4, Style::Histogram)}, {0});
    d << pane("mfi", "Money Flow Index", "MFI", volume, {p("Length", 14)}, {out("MFI", 2)}, {80, 20}, 0, 100);
    d << pane("ad", "Accumulation/Distribution", "A/D", volume, {}, {out("A/D", 3)});
    d << pane("chaikin", "Chaikin Oscillator", "Chaikin", volume, {p("Fast", 3), p("Slow", 10)},
              {out("Chaikin", 0)}, {0});
    d << pane("efi", "Elder Force Index", "EFI", volume, {p("Length", 13)}, {out("EFI", 5, Style::Histogram)}, {0});
    d << pane("eom", "Ease of Movement", "EOM", volume, {p("Length", 14)}, {out("EOM", 3)}, {0});
    d << pane("vo", "Volume Oscillator", "VO", volume, {p("Fast", 5), p("Slow", 10)}, {out("VO %", 1)}, {0});
    d << pane("pvt", "Price Volume Trend", "PVT", volume, {}, {out("PVT", 0)});
    d << pane("nvi", "Negative Volume Index", "NVI", volume, {p("EMA length", 255)},
              {out("NVI", 0), out("EMA", 1)});
    return d;
}

} // namespace

const QVector<Def> &all() {
    static const QVector<Def> defs = build();
    return defs;
}

const Def *find(const QString &id) {
    for (const Def &d : all())
        if (d.id == id)
            return &d;
    return nullptr;
}

Line closes(const Bars &bars) { return field(bars, &Bar::close); }

Line sma(const Line &s, int n) {
    Line r = sum(s, n);
    for (double &v : r)
        v /= n;
    return r;
}

Line ema(const Line &s, int n) { return smoothed(s, n, 2.0 / (n + 1)); }
Line rma(const Line &s, int n) { return smoothed(s, n, 1.0 / n); }

Line wma(const Line &s, int n) {
    Line r = blank(s.size());
    const double weights = n * (n + 1) / 2.0;
    for (qsizetype i = n - 1; i < s.size(); ++i) {
        double total = 0;
        bool ok = true;
        for (int k = 0; k < n && ok; ++k) {
            ok = valid(s[i - k]);
            total += s[i - k] * (n - k);
        }
        if (ok)
            r[i] = total / weights;
    }
    return r;
}

Line stdev(const Line &s, int n) {
    const Line mean = sma(s, n);
    Line r = blank(s.size());
    for (qsizetype i = n - 1; i < s.size(); ++i) {
        if (!valid(mean[i]))
            continue;
        double total = 0;
        for (qsizetype j = i - n + 1; j <= i; ++j)
            total += (s[j] - mean[i]) * (s[j] - mean[i]);
        r[i] = std::sqrt(total / n);
    }
    return r;
}

Line highest(const Line &s, int n) {
    Line r = blank(s.size());
    for (qsizetype i = n - 1; i < s.size(); ++i) {
        double m = -std::numeric_limits<double>::infinity();
        for (qsizetype j = i - n + 1; j <= i; ++j)
            m = std::max(m, s[j]);
        r[i] = m;
    }
    return r;
}

Line lowest(const Line &s, int n) {
    Line r = blank(s.size());
    for (qsizetype i = n - 1; i < s.size(); ++i) {
        double m = std::numeric_limits<double>::infinity();
        for (qsizetype j = i - n + 1; j <= i; ++j)
            m = std::min(m, s[j]);
        r[i] = m;
    }
    return r;
}

Line trueRange(const Bars &b) {
    Line r(b.size());
    for (qsizetype i = 0; i < b.size(); ++i) {
        r[i] = b[i].high - b[i].low;
        if (i > 0)
            r[i] = std::max({r[i], std::abs(b[i].high - b[i - 1].close), std::abs(b[i].low - b[i - 1].close)});
    }
    return r;
}

Bars heikinAshi(const Bars &bars) {
    Bars r = bars;
    for (qsizetype i = 0; i < bars.size(); ++i) {
        const Bar &b = bars[i];
        r[i].close = (b.open + b.high + b.low + b.close) / 4;
        r[i].open = i == 0 ? (b.open + b.close) / 2 : (r[i - 1].open + r[i - 1].close) / 2;
        r[i].high = std::max({b.high, r[i].open, r[i].close});
        r[i].low = std::min({b.low, r[i].open, r[i].close});
    }
    return r;
}

Result compute(const QString &id, const Bars &b, QVector<double> prm, const Context &context) {
    Result res;
    const Def *def = find(id);
    if (!def)
        return res;
    for (qsizetype i = prm.size(); i < def->params.size(); ++i)
        prm << def->params[i].value;
    for (qsizetype i = 0; i < def->params.size(); ++i)
        prm[i] = std::clamp(prm[i], def->params[i].min, def->params[i].max);
    auto n = [&](int i) { return whole(prm[i]); };

    const qsizetype size = b.size();
    const Line c = closes(b), h = field(b, &Bar::high), l = field(b, &Bar::low), v = field(b, &Bar::volume);
    QVector<Line> &o = res.lines;

    if (id == "sma") o << sma(c, n(0));
    else if (id == "ema") o << ema(c, n(0));
    else if (id == "wma") o << wma(c, n(0));
    else if (id == "smma") o << rma(c, n(0));
    else if (id == "hma") {
        const int len = std::max(2, n(0));
        const Line half = wma(c, len / 2), full = wma(c, len);
        Line raw(size);
        for (qsizetype i = 0; i < size; ++i)
            raw[i] = 2 * half[i] - full[i];
        o << wma(raw, whole(std::sqrt(len)));
    } else if (id == "dema") {
        const Line e1 = ema(c, n(0)), e2 = ema(e1, n(0));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            r[i] = 2 * e1[i] - e2[i];
        o << r;
    } else if (id == "tema") {
        const Line e1 = ema(c, n(0)), e2 = ema(e1, n(0)), e3 = ema(e2, n(0));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            r[i] = 3 * e1[i] - 3 * e2[i] + e3[i];
        o << r;
    } else if (id == "vwma") {
        Line cv(size);
        for (qsizetype i = 0; i < size; ++i)
            cv[i] = c[i] * v[i];
        const Line top = sum(cv, n(0)), bottom = sum(v, n(0));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (bottom[i] > 0)
                r[i] = top[i] / bottom[i];
        o << r;
    } else if (id == "alma") {
        const int len = n(0);
        const double m = prm[1] * (len - 1), s = len / prm[2];
        QVector<double> w(len);
        double norm = 0;
        for (int k = 0; k < len; ++k)
            norm += w[k] = std::exp(-((k - m) * (k - m)) / (2 * s * s));
        Line r = blank(size);
        for (qsizetype i = len - 1; i < size; ++i) {
            double total = 0;
            for (int k = 0; k < len; ++k)
                total += c[i - len + 1 + k] * w[k];
            r[i] = total / norm;
        }
        o << r;
    } else if (id == "kama") {
        const int len = n(0);
        const double fast = 2.0 / (n(1) + 1), slow = 2.0 / (n(2) + 1);
        Line r = blank(size);
        for (qsizetype i = len; i < size; ++i) {
            const double change = std::abs(c[i] - c[i - len]);
            double noise = 0;
            for (qsizetype j = i - len + 1; j <= i; ++j)
                noise += std::abs(c[j] - c[j - 1]);
            const double er = noise > 0 ? change / noise : 0;
            const double sc = std::pow(er * (fast - slow) + slow, 2);
            const double prev = valid(r[i - 1]) ? r[i - 1] : c[i - 1];
            r[i] = prev + sc * (c[i] - prev);
        }
        o << r;
    } else if (id == "lsma") o << linreg(c, n(0));
    else if (id == "mcginley") {
        const int len = n(0);
        Line r = blank(size);
        const Line seed = ema(c, len);
        for (qsizetype i = 0; i < size; ++i) {
            if (i > 0 && valid(r[i - 1]) && r[i - 1] != 0)
                r[i] = r[i - 1] + (c[i] - r[i - 1]) / (len * std::pow(c[i] / r[i - 1], 4));
            else
                r[i] = seed[i];
        }
        o << r;
    } else if (id == "ribbon") {
        for (int k = 0; k < 4; ++k)
            o << ema(c, n(k));
    } else if (id == "vwap") {
        const Line tp = hlc3(b);
        Line r(size);
        double pv = 0, vv = 0;
        qint64 day = -1;
        // Anchored to each UTC day below a day's candles, to each week at a
        // day or more.
        const qint64 period = context.intervalMinutes >= 1440 ? 7 * 86400 : 86400;
        for (qsizetype i = 0; i < size; ++i) {
            const qint64 d = (b[i].time + (period > 86400 ? 3 * 86400 : 0)) / period;
            if (d != day)
                pv = vv = 0, day = d;
            pv += tp[i] * v[i];
            vv += v[i];
            r[i] = vv > 0 ? pv / vv : tp[i];
        }
        o << r;
    } else if (id == "bb" || id == "bbpct" || id == "bbw") {
        const Line mid = sma(c, n(0)), sd = stdev(c, n(0));
        Line up = blank(size), lo = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            up[i] = mid[i] + prm[1] * sd[i], lo[i] = mid[i] - prm[1] * sd[i];
        if (id == "bb")
            o << up << mid << lo;
        else {
            Line r = blank(size);
            for (qsizetype i = 0; i < size; ++i)
                if (up[i] > lo[i])
                    r[i] = id == "bbpct" ? (c[i] - lo[i]) / (up[i] - lo[i]) : 100 * (up[i] - lo[i]) / mid[i];
            o << r;
        }
    } else if (id == "kc") {
        const Line mid = ema(c, n(0)), range = atr(b, n(2));
        Line up(size), lo(size);
        for (qsizetype i = 0; i < size; ++i)
            up[i] = mid[i] + prm[1] * range[i], lo[i] = mid[i] - prm[1] * range[i];
        o << up << mid << lo;
    } else if (id == "dc") {
        const Line up = highest(h, n(0)), lo = lowest(l, n(0));
        Line mid(size);
        for (qsizetype i = 0; i < size; ++i)
            mid[i] = (up[i] + lo[i]) / 2;
        o << up << mid << lo;
    } else if (id == "env") {
        const Line mid = sma(c, n(0));
        Line up(size), lo(size);
        for (qsizetype i = 0; i < size; ++i)
            up[i] = mid[i] * (1 + prm[1] / 100), lo[i] = mid[i] * (1 - prm[1] / 100);
        o << up << mid << lo;
    } else if (id == "lrc") {
        // One straight channel over the last `length` bars, as on most desks.
        const int len = std::min<int>(n(0), size);
        Line up = blank(size), mid = blank(size), lo = blank(size);
        if (len >= 2) {
            const qsizetype start = size - len;
            double xm = (len - 1) / 2.0, ym = 0, xx = 0, xy = 0;
            for (int k = 0; k < len; ++k)
                ym += c[start + k];
            ym /= len;
            for (int k = 0; k < len; ++k)
                xx += (k - xm) * (k - xm), xy += (k - xm) * (c[start + k] - ym);
            const double slope = xy / xx;
            double dev = 0;
            for (int k = 0; k < len; ++k) {
                const double fit = ym + slope * (k - xm);
                dev += (c[start + k] - fit) * (c[start + k] - fit);
            }
            dev = std::sqrt(dev / len);
            for (int k = 0; k < len; ++k) {
                const double fit = ym + slope * (k - xm);
                mid[start + k] = fit, up[start + k] = fit + prm[1] * dev, lo[start + k] = fit - prm[1] * dev;
            }
        }
        o << up << mid << lo;
    } else if (id == "ichimoku") {
        auto donchianMid = [&](int len) {
            const Line hh = highest(h, len), ll = lowest(l, len);
            Line r(size);
            for (qsizetype i = 0; i < size; ++i)
                r[i] = (hh[i] + ll[i]) / 2;
            return r;
        };
        const Line conv = donchianMid(n(0)), base = donchianMid(n(1)), spanB = donchianMid(n(2));
        Line spanA(size);
        for (qsizetype i = 0; i < size; ++i)
            spanA[i] = (conv[i] + base[i]) / 2;
        const int shift = n(3) - 1;
        o << conv << base << c << spanA << spanB;
        res.shifts = {0, 0, -shift, shift, shift};
    } else if (id == "psar") {
        Line r = blank(size);
        if (size > 1) {
            bool up = b[1].close >= b[0].close;
            double sar = up ? b[0].low : b[0].high, ep = up ? b[0].high : b[0].low, af = prm[0];
            for (qsizetype i = 1; i < size; ++i) {
                sar = sar + af * (ep - sar);
                if (up) {
                    sar = std::min({sar, b[i - 1].low, i > 1 ? b[i - 2].low : b[i - 1].low});
                    if (b[i].low < sar) {
                        up = false, sar = ep, ep = b[i].low, af = prm[0];
                    } else if (b[i].high > ep) {
                        ep = b[i].high, af = std::min(af + prm[1], prm[2]);
                    }
                } else {
                    sar = std::max({sar, b[i - 1].high, i > 1 ? b[i - 2].high : b[i - 1].high});
                    if (b[i].high > sar) {
                        up = true, sar = ep, ep = b[i].high, af = prm[0];
                    } else if (b[i].low < ep) {
                        ep = b[i].low, af = std::min(af + prm[1], prm[2]);
                    }
                }
                r[i] = sar;
            }
        }
        o << r;
    } else if (id == "supertrend") {
        const Line range = atr(b, n(0)), mid = hl2(b);
        Line upLine = blank(size), downLine = blank(size);
        double upper = NaN, lower = NaN;
        int dir = 1;
        for (qsizetype i = 0; i < size; ++i) {
            if (!valid(range[i]))
                continue;
            double u = mid[i] + prm[1] * range[i], lo = mid[i] - prm[1] * range[i];
            if (valid(lower) && !(lo > lower || c[i - 1] < lower))
                lo = lower;
            if (valid(upper) && !(u < upper || c[i - 1] > upper))
                u = upper;
            if (valid(upper)) {
                if (dir == -1 && c[i] > upper)
                    dir = 1;
                else if (dir == 1 && c[i] < lower)
                    dir = -1;
            }
            upper = u, lower = lo;
            (dir == 1 ? upLine : downLine)[i] = dir == 1 ? lower : upper;
        }
        o << upLine << downLine;
    } else if (id == "chandelier") {
        const Line range = atr(b, n(0)), hh = highest(h, n(0)), ll = lowest(l, n(0));
        Line longStop = blank(size), shortStop = blank(size);
        int dir = 1;
        double ls = NaN, ss = NaN;
        for (qsizetype i = 0; i < size; ++i) {
            if (!valid(range[i]) || !valid(hh[i]))
                continue;
            double nl = hh[i] - prm[1] * range[i], ns = ll[i] + prm[1] * range[i];
            if (valid(ls) && c[i - 1] > ls)
                nl = std::max(nl, ls);
            if (valid(ss) && c[i - 1] < ss)
                ns = std::min(ns, ss);
            if (valid(ss) && c[i] > ss)
                dir = 1;
            else if (valid(ls) && c[i] < ls)
                dir = -1;
            ls = nl, ss = ns;
            (dir == 1 ? longStop : shortStop)[i] = dir == 1 ? ls : ss;
        }
        o << longStop << shortStop;
    } else if (id == "zigzag") {
        Line r = blank(size);
        if (size > 1) {
            const double dev = prm[0] / 100;
            qsizetype pivot = 0;
            int dir = 0;
            double extreme = c[0];
            r[0] = c[0];
            for (qsizetype i = 1; i < size; ++i) {
                if (dir >= 0 && b[i].high >= extreme && dir == 1) {
                    extreme = b[i].high, pivot = i;
                } else if (dir <= 0 && b[i].low <= extreme && dir == -1) {
                    extreme = b[i].low, pivot = i;
                } else if (dir != -1 && b[i].low <= extreme * (1 - dev)) {
                    r[pivot] = extreme;
                    dir = -1, extreme = b[i].low, pivot = i;
                } else if (dir != 1 && b[i].high >= extreme * (1 + dev)) {
                    r[pivot] = extreme;
                    dir = 1, extreme = b[i].high, pivot = i;
                }
            }
            r[pivot] = extreme;
            r[size - 1] = valid(r[size - 1]) ? r[size - 1] : c[size - 1];
        }
        o << r;
    } else if (id == "pivots") {
        // Classic floor pivots from the previous UTC day, held through the day.
        QVector<Line> lines(7, blank(size));
        qint64 day = -1;
        // The levels step at each new day; the last bar of the day before is
        // left empty so the steps don't join with a slanted line.
        double dh = 0, dl = 0, dc = 0, ph = NaN, pl = NaN, pc = NaN;
        for (qsizetype i = 0; i < size; ++i) {
            const qint64 d = b[i].time / 86400;
            if (d != day) {
                if (day >= 0)
                    ph = dh, pl = dl, pc = dc;
                day = d, dh = b[i].high, dl = b[i].low;
            }
            dh = std::max(dh, b[i].high), dl = std::min(dl, b[i].low), dc = b[i].close;
            if (valid(pc) && context.intervalMinutes < 1440) {
                const double pp = (ph + pl + pc) / 3;
                lines[0][i] = ph + 2 * (pp - pl);
                lines[1][i] = pp + (ph - pl);
                lines[2][i] = 2 * pp - pl;
                lines[3][i] = pp;
                lines[4][i] = 2 * pp - ph;
                lines[5][i] = pp - (ph - pl);
                lines[6][i] = pl - 2 * (ph - pp);
                if (i > 0 && b[i - 1].time / 86400 != d)
                    for (Line &x : lines)
                        x[i - 1] = NaN;
            }
        }
        o = lines;
    } else if (id == "adx") {
        Line plusDm(size, 0), minusDm(size, 0);
        for (qsizetype i = 1; i < size; ++i) {
            const double upMove = b[i].high - b[i - 1].high, downMove = b[i - 1].low - b[i].low;
            plusDm[i] = upMove > downMove && upMove > 0 ? upMove : 0;
            minusDm[i] = downMove > upMove && downMove > 0 ? downMove : 0;
        }
        const Line tr = rma(trueRange(b), n(0)), pdm = rma(plusDm, n(0)), mdm = rma(minusDm, n(0));
        Line plus = blank(size), minus = blank(size), dx = blank(size);
        for (qsizetype i = 0; i < size; ++i) {
            if (!(tr[i] > 0))
                continue;
            plus[i] = 100 * pdm[i] / tr[i], minus[i] = 100 * mdm[i] / tr[i];
            const double total = plus[i] + minus[i];
            dx[i] = total > 0 ? 100 * std::abs(plus[i] - minus[i]) / total : 0;
        }
        o << rma(dx, n(1)) << plus << minus;
    } else if (id == "aroon") {
        const int len = n(0);
        Line up = blank(size), down = blank(size);
        for (qsizetype i = len; i < size; ++i) {
            qsizetype hi = i, lo = i;
            for (qsizetype j = i - len; j <= i; ++j) {
                if (b[j].high >= b[hi].high)
                    hi = j;
                if (b[j].low <= b[lo].low)
                    lo = j;
            }
            up[i] = 100.0 * (len - (i - hi)) / len, down[i] = 100.0 * (len - (i - lo)) / len;
        }
        o << up << down;
    } else if (id == "vortex") {
        Line vp(size, NaN), vm(size, NaN);
        for (qsizetype i = 1; i < size; ++i)
            vp[i] = std::abs(b[i].high - b[i - 1].low), vm[i] = std::abs(b[i].low - b[i - 1].high);
        Line tr = trueRange(b);
        if (!tr.isEmpty())
            tr[0] = NaN;
        const Line sp = sum(vp, n(0)), sm = sum(vm, n(0)), st = sum(tr, n(0));
        Line a = blank(size), d = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (st[i] > 0)
                a[i] = sp[i] / st[i], d[i] = sm[i] / st[i];
        o << a << d;
    } else if (id == "chop") {
        const int len = n(0);
        const Line st = sum(trueRange(b), len), hh = highest(h, len), ll = lowest(l, len);
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (hh[i] > ll[i])
                r[i] = 100 * std::log10(st[i] / (hh[i] - ll[i])) / std::log10(len);
        o << r;
    } else if (id == "dpo") {
        const Line mean = sma(c, n(0));
        const int back = n(0) / 2 + 1;
        Line r = blank(size);
        for (qsizetype i = back; i < size; ++i)
            r[i] = c[i] - mean[i - back];
        o << r;
    } else if (id == "rsi") o << rsi(c, n(0));
    else if (id == "macd" || id == "ppo") {
        const Line fast = ema(c, n(0)), slow = ema(c, n(1));
        Line line = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            line[i] = id == "macd" ? fast[i] - slow[i] : 100 * (fast[i] - slow[i]) / slow[i];
        const Line signal = ema(line, n(2));
        o << sub(line, signal) << line << signal;
    } else if (id == "stoch") {
        const Line k = sma(stochastic(c, h, l, n(0)), n(1));
        o << k << sma(k, n(2));
    } else if (id == "stochrsi") {
        const Line r = rsi(c, n(0));
        const Line k = sma(stochastic(r, r, r, n(1)), n(2));
        o << k << sma(k, n(3));
    } else if (id == "cci") {
        const Line tp = hlc3(b), mean = sma(tp, n(0));
        Line r = blank(size);
        for (qsizetype i = n(0) - 1; i < size; ++i) {
            double dev = 0;
            for (qsizetype j = i - n(0) + 1; j <= i; ++j)
                dev += std::abs(tp[j] - mean[i]);
            dev /= n(0);
            if (dev > 0)
                r[i] = (tp[i] - mean[i]) / (0.015 * dev);
        }
        o << r;
    } else if (id == "willr") {
        Line r = stochastic(c, h, l, n(0));
        for (double &x : r)
            x -= 100;
        o << r;
    } else if (id == "mom") {
        Line r = blank(size);
        for (qsizetype i = n(0); i < size; ++i)
            r[i] = c[i] - c[i - n(0)];
        o << r;
    } else if (id == "roc") o << roc(c, n(0));
    else if (id == "trix") {
        Line logs(size);
        for (qsizetype i = 0; i < size; ++i)
            logs[i] = std::log(c[i]);
        const Line e = ema(ema(ema(logs, n(0)), n(0)), n(0));
        Line r = blank(size);
        for (qsizetype i = 1; i < size; ++i)
            r[i] = 10000 * (e[i] - e[i - 1]);
        o << r;
    } else if (id == "ao") o << sub(sma(hl2(b), n(0)), sma(hl2(b), n(1)));
    else if (id == "uo") {
        Line bp = blank(size), tr = blank(size);
        for (qsizetype i = 1; i < size; ++i) {
            const double low = std::min(b[i].low, b[i - 1].close), high = std::max(b[i].high, b[i - 1].close);
            bp[i] = b[i].close - low, tr[i] = high - low;
        }
        auto avg = [&](int len) {
            const Line a = sum(bp, len), t = sum(tr, len);
            Line r = blank(size);
            for (qsizetype i = 0; i < size; ++i)
                if (t[i] > 0)
                    r[i] = a[i] / t[i];
            return r;
        };
        const Line a1 = avg(n(0)), a2 = avg(n(1)), a3 = avg(n(2));
        Line r(size);
        for (qsizetype i = 0; i < size; ++i)
            r[i] = 100 * (4 * a1[i] + 2 * a2[i] + a3[i]) / 7;
        o << r;
    } else if (id == "tsi") {
        Line pc = blank(size), apc = blank(size);
        for (qsizetype i = 1; i < size; ++i)
            pc[i] = c[i] - c[i - 1], apc[i] = std::abs(pc[i]);
        const Line top = ema(ema(pc, n(0)), n(1)), bottom = ema(ema(apc, n(0)), n(1));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (bottom[i] > 0)
                r[i] = 100 * top[i] / bottom[i];
        o << r << ema(r, n(2));
    } else if (id == "coppock") {
        const Line a = roc(c, n(1)), d = roc(c, n(2));
        Line total(size);
        for (qsizetype i = 0; i < size; ++i)
            total[i] = a[i] + d[i];
        o << wma(total, n(0));
    } else if (id == "fisher") {
        const Line mid = hl2(b), hh = highest(mid, n(0)), ll = lowest(mid, n(0));
        Line fish = blank(size), trig = blank(size);
        double value = 0, prev = 0;
        for (qsizetype i = 0; i < size; ++i) {
            if (!valid(hh[i]))
                continue;
            const double range = hh[i] - ll[i];
            value = 0.66 * ((range > 0 ? (mid[i] - ll[i]) / range : 0.5) - 0.5) + 0.67 * value;
            value = std::clamp(value, -0.999, 0.999);
            const double f = 0.5 * std::log((1 + value) / (1 - value)) + 0.5 * prev;
            trig[i] = prev, fish[i] = f, prev = f;
        }
        o << fish << trig;
    } else if (id == "elder") {
        const Line e = ema(c, n(0));
        o << sub(h, e) << sub(l, e);
    } else if (id == "cmo") {
        Line up = blank(size), down = blank(size);
        for (qsizetype i = 1; i < size; ++i)
            up[i] = std::max(c[i] - c[i - 1], 0.0), down[i] = std::max(c[i - 1] - c[i], 0.0);
        const Line su = sum(up, n(0)), sd = sum(down, n(0));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (su[i] + sd[i] > 0)
                r[i] = 100 * (su[i] - sd[i]) / (su[i] + sd[i]);
        o << r;
    } else if (id == "crsi") {
        Line streak(size, 0);
        for (qsizetype i = 1; i < size; ++i)
            streak[i] = c[i] > c[i - 1] ? std::max(streak[i - 1], 0.0) + 1
                        : c[i] < c[i - 1] ? std::min(streak[i - 1], 0.0) - 1
                                          : 0;
        const Line a = rsi(c, n(0)), s = rsi(streak, n(1)), change = roc(c, 1);
        const int len = n(2);
        Line r = blank(size);
        for (qsizetype i = len; i < size; ++i) {
            int below = 0;
            for (qsizetype j = i - len; j < i; ++j)
                below += change[j] < change[i];
            r[i] = (a[i] + s[i] + 100.0 * below / len) / 3;
        }
        o << r;
    } else if (id == "atr") o << atr(b, n(0));
    else if (id == "hv") {
        Line ret = blank(size);
        for (qsizetype i = 1; i < size; ++i)
            ret[i] = std::log(c[i] / c[i - 1]);
        Line r = stdev(ret, n(0));
        const double perYear = 525600.0 / std::max(1, context.intervalMinutes);
        for (double &x : r)
            x *= 100 * std::sqrt(perYear);
        o << r;
    } else if (id == "stdev") o << stdev(c, n(0));
    else if (id == "mass") {
        Line range(size);
        for (qsizetype i = 0; i < size; ++i)
            range[i] = b[i].high - b[i].low;
        const Line e1 = ema(range, 9), e2 = ema(e1, 9);
        Line ratio = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (e2[i] > 0)
                ratio[i] = e1[i] / e2[i];
        o << sum(ratio, n(0));
    } else if (id == "volume") o << v << sma(v, n(0));
    else if (id == "obv") {
        Line r(size);
        double total = 0;
        for (qsizetype i = 0; i < size; ++i) {
            if (i > 0)
                total += c[i] > c[i - 1] ? v[i] : c[i] < c[i - 1] ? -v[i] : 0;
            r[i] = total;
        }
        o << r;
    } else if (id == "cmf") {
        Line mfv(size);
        for (qsizetype i = 0; i < size; ++i) {
            const double range = b[i].high - b[i].low;
            mfv[i] = range > 0 ? ((c[i] - l[i]) - (h[i] - c[i])) / range * v[i] : 0;
        }
        const Line top = sum(mfv, n(0)), bottom = sum(v, n(0));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (bottom[i] > 0)
                r[i] = top[i] / bottom[i];
        o << r;
    } else if (id == "mfi") {
        const Line tp = hlc3(b);
        Line pos = blank(size), neg = blank(size);
        for (qsizetype i = 1; i < size; ++i) {
            const double flow = tp[i] * v[i];
            pos[i] = tp[i] > tp[i - 1] ? flow : 0, neg[i] = tp[i] < tp[i - 1] ? flow : 0;
        }
        const Line sp = sum(pos, n(0)), sn = sum(neg, n(0));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (valid(sp[i]))
                r[i] = sn[i] == 0 ? 100 : 100 - 100 / (1 + sp[i] / sn[i]);
        o << r;
    } else if (id == "ad") o << accumulationDistribution(b);
    else if (id == "chaikin") {
        const Line ad = accumulationDistribution(b);
        o << sub(ema(ad, n(0)), ema(ad, n(1)));
    } else if (id == "efi") {
        Line force = blank(size);
        for (qsizetype i = 1; i < size; ++i)
            force[i] = (c[i] - c[i - 1]) * v[i];
        o << ema(force, n(0));
    } else if (id == "eom") {
        const Line mid = hl2(b);
        Line raw = blank(size);
        for (qsizetype i = 1; i < size; ++i) {
            const double range = b[i].high - b[i].low;
            if (v[i] > 0 && range > 0)
                raw[i] = (mid[i] - mid[i - 1]) * range / v[i] * 10000;
            else
                raw[i] = 0;
        }
        o << sma(raw, n(0));
    } else if (id == "vo") {
        const Line fast = ema(v, n(0)), slow = ema(v, n(1));
        Line r = blank(size);
        for (qsizetype i = 0; i < size; ++i)
            if (slow[i] > 0)
                r[i] = 100 * (fast[i] - slow[i]) / slow[i];
        o << r;
    } else if (id == "pvt") {
        Line r(size);
        double total = 0;
        for (qsizetype i = 0; i < size; ++i) {
            if (i > 0 && c[i - 1] != 0)
                total += (c[i] - c[i - 1]) / c[i - 1] * v[i];
            r[i] = total;
        }
        o << r;
    } else if (id == "nvi") {
        Line r(size);
        double value = 1000;
        for (qsizetype i = 0; i < size; ++i) {
            if (i > 0 && v[i] < v[i - 1] && c[i - 1] != 0)
                value += value * (c[i] - c[i - 1]) / c[i - 1];
            r[i] = value;
        }
        o << r << ema(r, n(0));
    }

    while (res.shifts.size() < o.size())
        res.shifts << 0;
    return res;
}

} // namespace ind
