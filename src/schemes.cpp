#include "schemes.h"

#include "theme.h"

namespace {

Schemes *g_instance = nullptr;

Scheme make(const char *name, bool light, const char *bg, const char *panel, const char *border, const char *grid,
            const char *text, const char *dim, const char *accent, const char *up, const char *down,
            std::initializer_list<const char *> palette) {
    Scheme s;
    s.name = name;
    s.light = light;
    s.bg = QColor(bg), s.panel = QColor(panel), s.border = QColor(border), s.grid = QColor(grid);
    s.text = QColor(text), s.dim = QColor(dim), s.accent = QColor(accent);
    s.up = QColor(up), s.down = QColor(down);
    for (const char *c : palette)
        s.palette << QColor(c);
    return s;
}

} // namespace

QColor Scheme::slot(int index) const {
    if (index == -1)
        return up;
    if (index == -2)
        return down;
    if (index == -3 || palette.isEmpty())
        return dim;
    return palette[index % palette.size()];
}

QVector<Scheme> Schemes::builtIn() {
    // name, light, background, panel, border, grid, text, dim, accent, up, down, eight line colors
    return {
        make("Deep Violet", false, "#110f18", "#18151f", "#2a2536", "#1d1a26", "#e6e1f0", "#8a839b", "#7c4dff",
             "#2fc48d", "#f2475c", {"#a78bfa", "#fbbf24", "#f472b6", "#22d3ee", "#34d399", "#fb7185", "#e2e8f0", "#60a5fa"}),
        make("Midnight", false, "#131722", "#171b26", "#2a2e39", "#1e222d", "#d1d4dc", "#787b86", "#2962ff",
             "#26a69a", "#ef5350", {"#2962ff", "#ff9800", "#e040fb", "#00bcd4", "#4caf50", "#f44336", "#b2b5be", "#ffeb3b"}),
        make("Paper", true, "#ffffff", "#f7f8fa", "#e0e3eb", "#f0f3fa", "#131722", "#787b86", "#2962ff",
             "#089981", "#f23645", {"#2962ff", "#ff9800", "#9c27b0", "#00acc1", "#43a047", "#e53935", "#5d606b", "#f9a825"}),
        make("Tokyo Night", false, "#1a1b26", "#16161e", "#292e42", "#20222f", "#c0caf5", "#565f89", "#7aa2f7",
             "#9ece6a", "#f7768e", {"#7aa2f7", "#e0af68", "#bb9af7", "#7dcfff", "#73daca", "#ff9e64", "#c0caf5", "#2ac3de"}),
        make("Catppuccin Mocha", false, "#1e1e2e", "#181825", "#313244", "#252536", "#cdd6f4", "#7f849c", "#cba6f7",
             "#a6e3a1", "#f38ba8", {"#89b4fa", "#f9e2af", "#cba6f7", "#89dceb", "#94e2d5", "#fab387", "#f5c2e7", "#b4befe"}),
        make("Catppuccin Latte", true, "#eff1f5", "#e6e9ef", "#ccd0da", "#e1e4ea", "#4c4f69", "#8c8fa1", "#8839ef",
             "#40a02b", "#d20f39", {"#1e66f5", "#df8e1d", "#8839ef", "#04a5e5", "#179299", "#fe640b", "#ea76cb", "#7287fd"}),
        make("Nord", false, "#2e3440", "#2a303b", "#434c5e", "#353c4a", "#eceff4", "#7b8394", "#88c0d0",
             "#a3be8c", "#bf616a", {"#81a1c1", "#ebcb8b", "#b48ead", "#88c0d0", "#8fbcbb", "#d08770", "#e5e9f0", "#5e81ac"}),
        make("Dracula", false, "#282a36", "#21222c", "#44475a", "#30323f", "#f8f8f2", "#7d82a8", "#bd93f9",
             "#50fa7b", "#ff5555", {"#bd93f9", "#f1fa8c", "#ff79c6", "#8be9fd", "#50fa7b", "#ffb86c", "#f8f8f2", "#6272a4"}),
        make("Gruvbox", false, "#282828", "#1d2021", "#3c3836", "#32302f", "#ebdbb2", "#928374", "#fe8019",
             "#b8bb26", "#fb4934", {"#83a598", "#fabd2f", "#d3869b", "#8ec07c", "#b8bb26", "#fe8019", "#ebdbb2", "#458588"}),
        make("Gruvbox Light", true, "#fbf1c7", "#f2e5bc", "#d5c4a1", "#ebdbb2", "#3c3836", "#7c6f64", "#af3a03",
             "#79740e", "#9d0006", {"#076678", "#b57614", "#8f3f71", "#427b58", "#79740e", "#af3a03", "#3c3836", "#458588"}),
        make("Solarized Dark", false, "#002b36", "#00252e", "#0e4452", "#073642", "#eee8d5", "#839496", "#268bd2",
             "#859900", "#dc322f", {"#268bd2", "#b58900", "#d33682", "#2aa198", "#859900", "#cb4b16", "#eee8d5", "#6c71c4"}),
        make("Solarized Light", true, "#fdf6e3", "#eee8d5", "#ddd6c1", "#eee8d5", "#073642", "#93a1a1", "#268bd2",
             "#859900", "#dc322f", {"#268bd2", "#b58900", "#d33682", "#2aa198", "#859900", "#cb4b16", "#586e75", "#6c71c4"}),
        make("One Dark", false, "#282c34", "#21252b", "#3e4451", "#2f333d", "#dcdfe4", "#7f848e", "#61afef",
             "#98c379", "#e06c75", {"#61afef", "#e5c07b", "#c678dd", "#56b6c2", "#98c379", "#d19a66", "#dcdfe4", "#be5046"}),
        make("Monokai", false, "#272822", "#1e1f1c", "#3e3d32", "#2f302a", "#f8f8f2", "#90908a", "#f92672",
             "#a6e22e", "#f92672", {"#66d9ef", "#e6db74", "#ae81ff", "#a1efe4", "#a6e22e", "#fd971f", "#f8f8f2", "#f92672"}),
        make("Rose Pine", false, "#191724", "#1f1d2e", "#26233a", "#211f30", "#e0def4", "#6e6a86", "#c4a7e7",
             "#9ccfd8", "#eb6f92", {"#c4a7e7", "#f6c177", "#ebbcba", "#9ccfd8", "#31748f", "#eb6f92", "#e0def4", "#908caa"}),
        make("Everforest", false, "#2d353b", "#272e33", "#475258", "#343f44", "#d3c6aa", "#859289", "#a7c080",
             "#a7c080", "#e67e80", {"#7fbbb3", "#dbbc7f", "#d699b6", "#83c092", "#a7c080", "#e69875", "#d3c6aa", "#e67e80"}),
        make("Kanagawa", false, "#1f1f28", "#16161d", "#2a2a37", "#252530", "#dcd7ba", "#727169", "#7e9cd8",
             "#98bb6c", "#e46876", {"#7e9cd8", "#e6c384", "#957fb8", "#7fb4ca", "#98bb6c", "#ffa066", "#dcd7ba", "#d27e99"}),
        make("Ayu Dark", false, "#0b0e14", "#0d1017", "#1c212b", "#131721", "#bfbdb6", "#636a72", "#e6b450",
             "#aad94c", "#f07178", {"#59c2ff", "#e6b450", "#d2a6ff", "#95e6cb", "#aad94c", "#ff8f40", "#bfbdb6", "#f07178"}),
        make("Synthwave", false, "#1a0f2e", "#140a26", "#3b1d5e", "#251443", "#f8e8ff", "#9d7cc0", "#ff2a9d",
             "#00f5d4", "#ff2a6d", {"#ff2a9d", "#fee440", "#b967ff", "#05d9e8", "#00f5d4", "#ff6c11", "#f8e8ff", "#7b61ff"}),
        make("Outrun", false, "#0d0221", "#0a0118", "#2d1b5e", "#1a0b3d", "#ffd6f5", "#8a6fb3", "#f706cf",
             "#2de2e6", "#fd1d53", {"#f706cf", "#f9c80e", "#9700cc", "#2de2e6", "#3cf0a0", "#ff6c11", "#ffd6f5", "#540d6e"}),
        make("Matrix", false, "#000000", "#020802", "#0d3010", "#061a08", "#33ff66", "#1f8a3a", "#00ff41",
             "#00ff41", "#0f6e2a", {"#00ff41", "#b6ff00", "#00c853", "#69f0ae", "#ccff90", "#64dd17", "#e8ffe8", "#1de9b6"}),
        make("Amber Terminal", false, "#0f0a00", "#140d00", "#3d2a00", "#1f1500", "#ffb000", "#a06e00", "#ffb000",
             "#ffcc33", "#a85a00", {"#ffb000", "#ffdd77", "#ff8c00", "#ffe0a0", "#ffc04d", "#d97b00", "#fff1cc", "#cc8800"}),
        make("Ocean", false, "#0b1622", "#0e1b29", "#1d3247", "#132436", "#cfe3f5", "#6c8aa8", "#3fa7ff",
             "#2ec4b6", "#ff6b6b", {"#3fa7ff", "#ffd166", "#c77dff", "#4cc9f0", "#2ec4b6", "#ff9f1c", "#cfe3f5", "#7b9acc"}),
        make("Blueprint", false, "#0a2a5e", "#08234f", "#2c5596", "#123a78", "#e8f1ff", "#8fb0e0", "#ffffff",
             "#e8f1ff", "#ffcc00", {"#ffffff", "#ffcc00", "#7fdbff", "#b8d4ff", "#7cff9e", "#ff9f80", "#cfe0ff", "#ffe680"}),
        make("Sakura", true, "#fff5f8", "#ffeef3", "#f4cfdc", "#fbe3eb", "#4a2b3a", "#a3788a", "#e05a8a",
             "#3aa676", "#e0447a", {"#7a5ae0", "#e09b2d", "#e05a8a", "#2d9fe0", "#3aa676", "#e06a2d", "#4a2b3a", "#b04ad0"}),
        make("High Contrast", false, "#000000", "#000000", "#4d4d4d", "#1a1a1a", "#ffffff", "#b3b3b3", "#ffff00",
             "#00ff00", "#ff0033", {"#00e5ff", "#ffff00", "#ff00ff", "#00ffff", "#00ff00", "#ff8800", "#ffffff", "#8888ff"}),
        make("Monochrome", false, "#111111", "#161616", "#2e2e2e", "#1c1c1c", "#e6e6e6", "#7a7a7a", "#e6e6e6",
             "#e6e6e6", "#5c5c5c", {"#ffffff", "#bdbdbd", "#9e9e9e", "#d6d6d6", "#8a8a8a", "#6e6e6e", "#f0f0f0", "#a8a8a8"}),
        make("Mono Light", true, "#fafafa", "#f2f2f2", "#d9d9d9", "#ececec", "#1a1a1a", "#808080", "#1a1a1a",
             "#1a1a1a", "#9a9a9a", {"#000000", "#555555", "#777777", "#333333", "#999999", "#444444", "#222222", "#666666"}),
    };
}

Schemes::Schemes(Theme *theme, QObject *parent) : QObject(parent), m_theme(theme), m_schemes(builtIn()) {
    g_instance = this;
    if (m_theme)
        connect(m_theme, &Theme::changed, this, [this] {
            if (m_current == "Omarchy")
                rebuild();
        });
    rebuild();
}

Schemes::~Schemes() {
    if (g_instance == this)
        g_instance = nullptr;
}

Schemes *Schemes::instance() {
    if (!g_instance)
        g_instance = new Schemes();
    return g_instance;
}

QStringList Schemes::names() const {
    QStringList list{"Omarchy"};
    for (const Scheme &s : m_schemes)
        list << s.name;
    return list;
}

void Schemes::setCurrent(const QString &name) {
    if (name == m_current || !names().contains(name))
        return;
    m_current = name;
    rebuild();
}

Scheme Schemes::fromTheme() const {
    Scheme s;
    s.name = "Omarchy";
    if (!m_theme)
        return builtIn().first();
    const QVariantMap c = m_theme->colors();
    auto pick = [&](const char *key, const QColor &fallback) {
        const QColor color = c.value(key).value<QColor>();
        return color.isValid() ? color : fallback;
    };
    s.light = m_theme->light();
    s.bg = m_theme->background();
    s.text = m_theme->foreground();
    s.accent = m_theme->accent();
    const QColor mix = s.light ? QColor(0, 0, 0) : QColor(255, 255, 255);
    auto blend = [&](const QColor &a, const QColor &b, double t) {
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                                a.blueF() + (b.blueF() - a.blueF()) * t);
    };
    s.panel = pick(s.light ? "lighter_background" : "dark_background", blend(s.bg, mix, 0.03));
    s.border = pick("selection", blend(s.bg, mix, 0.14));
    s.grid = blend(s.bg, mix, 0.06);
    s.dim = pick("dark_foreground", blend(s.bg, s.text, 0.5));
    if (s.dim == s.bg)
        s.dim = blend(s.bg, s.text, 0.5);
    s.up = pick("green", QColor("#26a69a"));
    s.down = pick("red", QColor("#ef5350"));
    s.palette = {pick("blue", s.accent),     pick("yellow", QColor("#e0af68")), pick("magenta", QColor("#bb9af7")),
                 pick("cyan", QColor("#7dcfff")), pick("bright_green", s.up),    pick("orange", QColor("#ff9e64")),
                 s.text,                     pick("bright_magenta", s.accent)};
    return s;
}

void Schemes::rebuild() {
    if (m_current == "Omarchy") {
        m_active = fromTheme();
    } else {
        for (const Scheme &s : m_schemes)
            if (s.name == m_current)
                m_active = s;
    }
    emit changed();
}

QVariantMap Schemes::preview(const QString &name) const {
    Scheme s = name == "Omarchy" ? fromTheme() : m_schemes.first();
    for (const Scheme &x : m_schemes)
        if (x.name == name)
            s = x;
    return {{"bg", s.bg}, {"panel", s.panel}, {"up", s.up}, {"down", s.down}, {"accent", s.accent}, {"text", s.text}};
}

QVariantMap Schemes::ui() const {
    const Scheme &s = m_active;
    const double luma = 0.299 * s.accent.redF() + 0.587 * s.accent.greenF() + 0.114 * s.accent.blueF();
    return {{"bg", s.bg},         {"panel", s.panel}, {"border", s.border}, {"grid", s.grid},
            {"text", s.text},     {"dim", s.dim},     {"accent", s.accent}, {"accentText", luma > 0.6 ? QColor("#000000") : QColor("#ffffff")},
            {"up", s.up},         {"down", s.down},   {"light", s.light}};
}

QVariantList Schemes::swatches() const {
    QVariantList list;
    for (const QColor &c : m_active.palette)
        list << c;
    list << m_active.up << m_active.down;
    return list;
}
