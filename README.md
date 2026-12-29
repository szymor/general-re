# General

A turn-based strategy game for Windows, Linux and macOS: a port of *The General* by NewGame Software (2000–2003), with a round world, network games and computer players written in Lua.

- [Packages and releases](docs/packages.md), [running a server](docs/server.md)
- [The game's window](docs/client.md), [rules](docs/mechanics.md), [writing a computer player](docs/ai-api.md)

To build it with the system's libraries (a C++20 compiler, CMake, wxWidgets, OpenSSL):

```bash
cmake -S . -B build && cmake --build build
```

## Licence

Copyright © 2026 Szymon Morawski

This program is free software: you can redistribute it and modify it under the terms of the GNU General Public License, version 3, as published by the Free Software Foundation. It comes **without any warranty**. The full text is in [LICENSE](LICENSE).

**This licence covers the port's own work only.** Other people's pictures, music and texts keep their own terms, listed in [ASSETS.md](ASSETS.md). In particular, the music (`assets/music`), the battle descriptions (`client/lang/battle_*.lang`) and the texts taken over from the original game belong to their authors. Nobody has given permission to use them, and this licence does not give any.
