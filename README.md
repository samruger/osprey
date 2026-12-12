# Osprey

![Osprey showing a desk of three Bitcoin charts](docs/screenshot.png)

A desk of live market charts, the way an exchange's pro view lays them out, as a small native app. Osprey only shows charts: it has no account, no keys and no orders.

- **Desks as tabs.** Each desk holds 1 to 12 charts in one of 15 layouts. Every chart has its own market, timeframe, chart type and indicators.
- **Every Kraken market**, about 1,300 of them, searchable and sorted by the day's volume.
- **Live.** 720 candles of history per chart, then candles update as trades happen over one shared WebSocket. Several charts showing the same market and timeframe share the same data.
- **65 indicators** in six groups: moving averages, bands and channels, trend, momentum, volatility and volume. Each one has editable settings and colors.
- **Nine timeframes:** 1m, 5m, 15m, 30m, 1h, 4h, 1D, 1W and 15D. These are the ones Kraken provides.
- **Six chart types:** candles, hollow candles, Heikin Ashi, OHLC bars, line and area.
- **29 color schemes.** "Omarchy" follows the desktop theme live.
- **Drawing tools:** trend line, ray, horizontal line, vertical line, rectangle and Fibonacci retracement. Each drawing is pinned to a time and price and belongs to the market, so it shows on every chart of that market at any timeframe.
- **Ask Claude about the charts.** The ✻ button in the top bar (or `A`) opens a Claude window on the desk next to the charts. Each question goes with the desk's charts as numbers, and the selected chart stays selected, so "this chart" means that one.
- The window title names the focused chart with its price and change, refreshed once a minute.
- Log scale, volume, grid, a countdown to the candle's close, the day's change, and a crosshair whose legends show every value under the pointer.

It's light enough for a small laptop. Charts are painted in C++, and a desk that isn't on screen costs nothing. Nine live charts use about 140 MB and about a tenth of one core.

## Indicators

| Group | Indicators |
|---|---|
| Moving averages | SMA, EMA, WMA, Hull, DEMA, TEMA, SMMA (RMA), VWMA, ALMA, KAMA, LSMA, McGinley Dynamic, MA Ribbon, VWAP |
| Bands & channels | Bollinger Bands, Keltner Channels, Donchian Channels, Envelopes, Linear Regression Channel |
| Trend | Ichimoku Cloud, Parabolic SAR, SuperTrend, Chandelier Exit, ZigZag, Pivot Points, ADX/DMI, Aroon, Vortex, Choppiness, DPO |
| Momentum | RSI, MACD, Stochastic, Stochastic RSI, CCI, Williams %R, Momentum, ROC, TRIX, Awesome Oscillator, Ultimate Oscillator, TSI, PPO, Coppock Curve, Fisher Transform, Elder Ray, CMO, Connors RSI |
| Volatility | ATR, Bollinger %B, Bollinger BandWidth, Historical Volatility, Standard Deviation, Mass Index |
| Volume | Volume, OBV, Chaikin Money Flow, MFI, Accumulation/Distribution, Chaikin Oscillator, Elder Force Index, Ease of Movement, Volume Oscillator, PVT, NVI |

Overlays are drawn on the price. The others each get their own pane under it.

## Shortcuts

Keys act on the focused chart, the one with the outline. Click a chart to focus it.

| Keys | Action |
|---|---|
| `M` or `/` | Change the chart's market |
| `1` – `9` | Timeframe: 1m 5m 15m 30m 1h 4h 1D 1W 15D |
| `I` | Indicators |
| `C` / `Shift+C` | Next or previous chart type |
| `Tab` / `Shift+Tab` | Next or previous chart |
| `F` | Fill the desk with the chart, or go back (`Esc` too) |
| `←` `→` | Scroll back and forth in time |
| `↑` `↓`, `+` `−` | Zoom in and out |
| `R` | Reset the chart's view |
| `O` | Log scale |
| `V` | Volume |
| `D` | Drawing tools |
| `Delete` | Remove the selected drawing |
| `Esc` | Stop drawing, or unselect a drawing |
| `A` | Ask Claude about the charts (`Esc` gives the keys back to the charts) |
| `Ctrl+T` / `Ctrl+W` | New desk / close desk |
| `F2` | Rename desk (or double-click its tab) |
| `Ctrl+1` – `9`, `Ctrl+Tab` | Go to a desk |
| `Ctrl+Shift+PgUp` / `PgDn` | Move the desk left or right |
| `L` / `Shift+L`, `Ctrl+L` | Next or previous layout, or pick one |
| `S` / `Shift+S` | Next or previous color scheme |
| `G` | Grid |
| `Ctrl++` / `Ctrl+−` | Bigger or smaller chart text |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo or redo any change to the desks |
| `?` or `F1` | All shortcuts |
| `Q` | Quit |

**Mouse:** the wheel zooms around the pointer, and Shift+wheel or a sideways swipe scrolls. Drag a chart to scroll it. Drag the price scale to stretch it, or the time scale to zoom. Double-click the price scale to fit it again, or the chart to reset it. Middle-click a tab to close its desk.

**Drawing:** pick a tool from ✎ in the chart's header (or `D`). Lines and boxes take two clicks or one drag; horizontal and vertical lines take one click. Click a drawing to select it, drag its body to move it or an end to reshape it, and press `Delete` or right-click it to remove it.

**Claude:** ✻ in the top bar, or `A`, opens Claude's window at the right of the desk; the charts share the rest. Clicking or typing in it doesn't change the selected chart, and the header shows which chart that is. `Enter` asks, `Shift+Enter` starts a new line, and `Esc` stops an answer or hands the keys back to the charts. ⤢ fills the desk with the conversation, and New starts over.

## Data and files

Market data comes from Kraken's public API: `api.kraken.com` for the market list and history, and `ws.kraken.com/v2` for live candles. No account or key is involved.

The desks and settings are saved in `~/.config/osprey/desks.json` as you change them, and drawings in `~/.config/osprey/drawings.json`.

Claude runs through Claude Code (`claude -p`) with your own sign-in. No API key is needed. With each question osprey sends the charts on the desk as text: market, timeframe, indicators and their settings, your drawings, and the candles on screen as CSV with each indicator's values. The selected chart gets up to 150 candles and each other chart 20. Claude Code runs with no tools, no MCP servers and none of your Claude Code settings, so it sees only what osprey sends. Nothing of the conversation is written to disk, and the process stops after five idle minutes.

`osprey probe BTC/USD 1` checks the feed without a window. It loads a market's history, waits for live candles and prints them.

## Build

```sh
bash bin/test                                                   # build into ~/.cache/osprey/build and run the tests
cmake --install ~/.cache/osprey/build --prefix ~/.local         # put it in the app launcher
```

Needs Qt 6 (base, declarative, websockets, svg, wayland) and CMake. The build goes to `~/.cache` because the source lives on a FAT card that can't hold program files. `scripts/i18n-english.py` rewrites `src/i18n/en.json` from the source's strings.

## License

Copyright (C) 2026 d

Osprey is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed in the hope that it will be useful, but without any warranty; see [LICENSE](LICENSE) for the full terms.
