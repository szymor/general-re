# General

**You rule one country. Conquer all the others before they conquer you.**

General is a turn-based strategy game for Windows, Linux and macOS. Grow grain, pay scientists, train generals and choose the right moment to march. You can play alone, with friends at one computer, or over the network.

It is a new version of *The General* by NewGame Software (2000–2003): the same rules apart from some [corrected mistakes](docs/bugs.md), a modern interface, and a world that can now be round.

![The start page, with Jan Matejko's Battle of Grunwald](docs/images/title.jpg)

## How it plays

Each turn is one year. Everybody gives orders, and then everything happens at once: battles, harvest, births, discoveries and, last of all, wages.

**Wage war on a globe.** Turn the world with the mouse, see who your neighbours are and what they think of you, and send your generals to attack or defend. Stripes show the land that changed hands last year. If you prefer a flat map, one button switches to it.

![The Borders page: neighbours, generals and the globe](docs/images/borders.png)

**Read how every battle went.** Your generals choose their tactics by themselves, and the better trained they are, the more they can do. The report follows each battle move by move.

![The Information page: last year's news and the report of a battle](docs/images/information.png)

**Out-think them.** Six sciences decide how many people your land feeds, what your grain is worth and how hard your soldiers hit. But scientists want to be paid every year, and so do soldiers.

![The Science page: six subjects and the scientists working on them](docs/images/science.png)

## What is in it

- **2 to 20 countries** on a round world, or on the square one of the original game
- **Three computer players.** *Standard* and *Advanced* come from the original. *Strategist* is new and by far the hardest to beat. None of them cheats
- **Several players at one computer**, taking turns
- **Network games** with rooms, passwords and chat. If you lose your connection, you can come back to your game
- **11 languages:** Czech, English, French, German, Italian, Polish, Portuguese (Brazil), Russian, Spanish, Turkish and Ukrainian

## Get the game

1. Open the [list of builds](https://github.com/szymor/general-re/actions/workflows/build.yml?query=is%3Asuccess) and choose the newest one. You need to be signed in to GitHub.
2. At the bottom of its page, under *Artifacts*, download `general-windows`, `general-linux` or `general-macos`. If yours is missing, look in an older build.
3. Unpack the download, and then the package inside it.

| System | Start | Needs |
|---|---|---|
| Windows | `general.exe` | Windows 10 (version 1903) or newer, 64 bit |
| Linux | `./general` | 64 bit, GTK 3, glibc 2.36 or newer (for example Debian 12 or Ubuntu 23.04) |
| macOS | `General` | macOS 11 or newer, Apple or Intel processor |

**Your system may warn you**, because the program is not signed. On Windows, choose *More info*, then *Run anyway*. On macOS, go to *System Settings → Privacy & Security* and choose *Open Anyway*.

The game has been played mostly on Linux so far. If something looks wrong on Windows or macOS, please [report it](https://github.com/szymor/general-re/issues).

## Your first year

1. Start a **New game**. For the first try, take the difficulty *Training*: it shows you the whole map.
2. On the **Economy** page, sow as much grain as you can. The largest possible amount is already set.
3. Sell what is left over and hire scientists with the money.
4. On the **Science** page, give them work.
5. Press **Next**, or Ctrl+Enter, and see what the year has brought.

Keep an eye on the *Outlook* on the Economy page: it warns you before you run out of money for wages. **F1** explains every page of the game.

## Play over the network

Choose **Network game**, enter your name and press **Connect**. The address of the official server is already filled in. Create a room or join one; nobody has to change anything in a router.

You can also [run your own server](docs/server.md).

## For the curious

- [The exact rules](docs/mechanics.md), with all formulas
- [Write your own computer player](docs/ai-api.md) in Lua
- [Build the game yourself](docs/client.md)
- [How packages are made](docs/packages.md)

## Licence

Copyright © 2026 Szymon Morawski

This program is free software: you can redistribute it and modify it under the terms of the GNU General Public License, version 3, as published by the Free Software Foundation. It comes **without any warranty**. The full text is in [LICENSE](LICENSE).

**This licence covers the port's own work only.** Other people's pictures, music and texts keep their own terms, listed in [ASSETS.md](ASSETS.md). In particular, the music (`assets/music`), the battle descriptions (`client/lang/battle_*.lang`) and the texts taken over from the original game belong to their authors. Nobody has given permission to use them, and this licence does not give any.
