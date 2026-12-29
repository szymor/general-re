# The game window

Single-player, hot-seat and network play. How network play works: [network.md](network.md). How to run a server: [server.md](server.md).

## Build and run

Needs CMake 3.24, a C++20 compiler, Lua 5.4, OpenSSL 3 and wxWidgets 3.2 or newer (Arch: `wxwidgets-gtk3`, Debian: `libwxgtk3.2-dev`). For music it also needs SDL3 and SDL3_mixer (Arch: `sdl3_mixer`); without them the game is built silent.

```bash
cmake -B build -G Ninja && cmake --build build
```

```bash
./build/client/general
```

`-DGENERAL_BUILD_CLIENT=OFF` leaves the window out. So far it has been built and tried only on Linux with GTK 3.

`-DGENERAL_DEFAULT_SERVER=HOST` sets the server that the page *Network game* suggests, with `:PORT` and `#FINGERPRINT` if needed; an empty value suggests none. The page shows it without the fingerprint, but the game knows it and warns if the server shows another one. Players can type another address, which the game remembers; the button *Official server* brings back the suggested one.

## Files of the player

Settings (with the keys of known servers and the place in a running network game), the Hall of Fame, the automatic save and the folder `scripts` for own computer players are in the user's data folder (on Linux `~/.general`). The options page shows the path. The variable `GENERAL_DATA` names another folder.

## Structure

| Folder | Content |
|---|---|
| `client/core` | No windows: turns and saves (`session`), the connection to a server (`network`), texts, reports, orders and forecasts, Hall of Fame, settings. Tested by `tests/client_test.cpp` |
| `client/ui` | wxWidgets. Buttons, sliders, tables, map and graphs are drawn by the program and look the same everywhere. Text fields, lists of choices, menus, message boxes and file dialogs are the system's own |
| `client/lang` | Texts, compiled into the program |

**New language:** copy the three `*_en.lang` files, translate the right-hand sides, and add the code to `Texts::languages()` and `client/CMakeLists.txt`, and draw the title with `tools/titles.sh` unless a picture with the same word exists (`title.picture`). A test reports missing texts and placeholders.

**Saves** (`.general`) hold the engine's save (version 4) and what the client adds: whose turn it is, the last year's events and map, and the generals' names. They are checked when loaded.

## Differences from the original

| Original | Port |
|---|---|
| *Next* works only after sowing | Always works, but asks if nothing is sown |
| No warning about unpaid wages | The outlook on the Economy page tells whether the wages are safe, depend on selling grain or fall short, and what helps; then up to three hints, for example about next year. A question before the turn ends if they fall short |
| *Die after move* unexplained | Explained in the options: an old general skips his last order |
| Saving to fixed places | Any file; an automatic save every year except in Expert games, continued from the start page |
| Export as XML | Table as CSV, graph as PNG |
| 3D graphs, scrolling help, *hide graphics* | Left out |
| Generals have quite different default names in Russian (Василий, Станислав…) | The English list in both languages, translated (Suvorov / Суворов…), so that players with different languages mean the same general |
| A square world, whose edges leave some countries few neighbours | A round world by default, shown as a globe or as a flat map (Mollweide) that turn with the mouse; both show the same world. The square world can be chosen for every new game |
| Seven boxes on the Economy page, small buttons, orders only in a right-click menu | Four rows whose buttons name the action and its amount; sowing starts with the maximum. Orders are buttons, and a click on the map attacks. Battles are listed only on the Information page |
| *Pass*, *Help* and *Exit* beside *Next* | One large *Next*; the rest, saving and options are in a menu. Ctrl+Enter ends the turn, Ctrl+1 to Ctrl+6 open the pages |
| The bar of a science shows saved work and this year's in one colour | The same total, with this year's part lighter |
| All options at any time | Rules and computer players are chosen on the page for new games; during a game only language, hints and music |
| MIDI music, listed in `general.ini` | The same tracks as OGG recordings in the same order, with a volume; own OGG files go into the folder `music` beside the settings. Needs SDL3_mixer when building, otherwise the game is silent. The folder `music` must lie beside the program (in a macOS bundle: `Resources/music`), so packages must include it |
| Game difficulty in % | Shown, but the formula is a guess (100 % at the largest settings, as in the original) |
