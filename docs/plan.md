# Porting plan: General

Status: stages 1 to 4 finished ([mechanics](mechanics.md), [bugs](bugs.md), [engine](engine.md), [computer player API](ai-api.md), [client](client.md)). Stage 5 is built ([design](network.md), [server guide](server.md)) and waits for its gate, a game over the internet.
Requirements come from [port.md](port.md) and our discussion. Where the two differ, this file records the later decision.

## 1. Decisions

| Topic | Decision |
|---|---|
| Stack | C++20, wxWidgets, CMake; Lua for AI |
| Platforms | Windows, Linux, macOS |
| Reference | `general.exe`, which identifies itself as 4.5h. The readme (4.5e) and help (4.5a) are older; the program wins where they disagree |
| Parity | Same game logic, not the same source or bit-exact results |
| Interface | Same screens and workflow, resizable and high-DPI aware |
| Server | Public, authoritative, IPv4 and IPv6. Nickname, optional room password, rejoin token. No accounts |
| Bugs | Original behaviour is kept and logged; you decide on each fix |
| Resources | You choose each replacement. If none suits you, the original is reused (section 6) |
| Languages | English and Russian first; Czech, German, Spanish, French, Italian, Polish, Brazilian Portuguese, Turkish and Ukrainian added 2026-12-28; translation files allow more |
| Not carried over | `.gen` saves, original network protocol, DirectPlay, old web servers, cheat-program detector |
| CI | GitHub Actions, near the end |

## 2. What has been checked

- The program is written in Delphi and is not packed. Ghidra's command-line analysis succeeds.
- 418 functions in the game's own code range decompile without failures. Window layouts and 192 event handler names were also extracted.
- Likely locations, identified from message references and still to be confirmed by reading:

| Address range | Likely content |
|---|---|
| `0x5012cc`-`0x5028f4` | Harvest, population, discoveries, wages, generals' training |
| `0x502a34`-`0x5050d4` | Battles, casualties, land capture, destruction of countries |
| `0x505648`-`0x509f09` | Probably computer players: hiring and yearly decisions |
| `0x51f358`-`0x51fac0` | Turn sequence and end of game |

- Random numbers use Borland's standard generator, so the port can reproduce the same sequences in tests.
- Floating-point code decompiles poorly at first (function return types are missing). It needs manual correction and checking against the disassembly.
- The original starts under Wine. Playing full turns there has not been tried yet.

## 3. Structure

```
engine/     rules, state, map generation, saves; no UI or network code
ai/         Lua host and scripts (standard, advanced)
protocol/   messages shared by client and server
server/     headless dedicated server
client/     wxWidgets application
tools/      comparison tools, scripts that prepare icons, titles and music
assets/     approved resources, with ASSETS.md recording their origin
docs/       mechanics, bugs, network and AI API documentation
tests/
```

Single-player, hot-seat and the server all use `engine`. Orders go in, and a new state plus events come out. Events carry message identifiers, not text, so every player sees their own language.

## 4. Stages

Each stage ends with something you can check. **Gate** means I stop for your approval.

### Stage 1: Mechanics
- Recover the data structures, formulas, constants, turn order and `dim.dat` format.
- Write `docs/mechanics.md`: map generation, economy, six sciences, generals, battles, capture, scoring, difficulty levels, options, and both AIs. Each rule cites its address in the program and is marked confirmed or uncertain.
- Start `docs/bugs.md`: behaviour, effect, suggested fix, your decision.
- Settle known contradictions, such as the prepared defence bonus (1.5 in the help, 1.75 in the readme).
- **Gate:** you review the mechanics and the first bug list.

### Stage 2: Engine
- Set up the repository and CMake build, then implement the rules and a new versioned save format.
- Unit tests per rule, plus comparison with the original from the same starting state and random seed. Any differences are explained in writing.
- Done when a complete game runs from the command line without a UI.

### Stage 3: Computer players
- Define the Lua API: a read-only view of what that country may know, and functions that issue orders. Same limits as a human player.
- Port the standard and advanced AIs. If the original looks at hidden information, I report it as a bug-list item first.
- Sandbox: no file, network or system access; memory and instruction limits; a failing script passes its turn.
- Document the API with a small example AI.
- Done when AI-only games finish reliably and their results resemble the original's.

### Stage 4: Client, single-player and hot-seat
- Order: new game and country choice, main window with its tabs, battle reports, graphs, Hall of Fame, options, save and load.
- Map, graphs and gauges are custom-drawn, for the same look on every platform. Placeholder graphics until section 6 is settled.
- **Gate:** you play it and comment.

### Stage 5: Network play
- **Gate first:** a detailed protocol document, based on section 5.
- Server, lobby, chat, turn timer, reconnection, host controls.
- Tests with several clients, lost connections, malformed messages, and IPv4 and IPv6.
- **Gate at the end:** you put a server on your VPS and play with someone.

### Stage 6: Resources
- Work through section 6. It can start any time after stage 1 and does not block the other stages.
- **Done** on 2026-12-28: every item in section 6 is decided.

### Stage 7: CI and release
- Build and test on all three systems, then package the client for each and the server for Linux.
- CI must pass a check that every file in `assets/` is listed in `ASSETS.md`.
- **Done** on 2026-12-28: `.github/workflows/build.yml` builds, tests, packages and starts the game on Linux (Debian 12), Windows Server 2025 and macOS 15, for Apple and Intel processors. `packaging/` holds what the packages need. See [packages](packages.md).
- **macOS left CI** on 2026-12-29 (owner's decision): GitHub had no free machines. The code still supports it, without automatic checks, and there is no ready package.
- **Program icon:** a knight's helmet, chosen on 2026-12-28 from seven candidates, among them the original's icon.
- **Licence:** GNU GPL 3.0 for the port's own work, chosen on 2026-12-29. It does not cover the original's music and texts.
- Open: signing certificates.
- Signing for Windows and macOS needs paid certificates; without them users see security warnings. Your decision then.

## 5. Network changes

| | Original | Port |
|---|---|---|
| Model | A player hosts; DirectPlay plus a web lobby | Dedicated public server; clients only connect outwards, so NAT is not a problem |
| Rules | Run on players' computers | Run only on the server |
| Hidden information | Protected by cheat detection | Never sent to players who may not see it |
| Disconnect | AI takes over | AI takes over; the player can rejoin with a token |

- One TLS connection over TCP per client, with versioned, size-limited messages.
- The server listens on IPv4 and IPv6. The client tries both and uses whichever works.
- Orders stay hidden until everyone finishes or time runs out, then all are processed together.
- The room creator sets options and may remove players. Rate limits and room limits protect the public server.
- Games are saved on the server each turn, so a restart does not lose them.
- Only the server operator can install AI scripts.

## 6. Resources

For each item below I bring you candidates to view or listen to, with source and licence. You then pick one, ask for others, or give your own. If nothing suits you, we reuse the original, and `ASSETS.md` records that.

| # | Item | Note |
|---|---|---|
| 1 | Title background (`g45m.gif`) | **Decided:** Jan Matejko, *Battle of Grunwald* (public domain). The original shows part of Franz Roubaud's *Battle of Borodino* panorama, 1912 |
| 2 | Game title and logo (3 GIFs) | **Decided:** the game is called "General" («Генерал» in Russian). Title drawn in Yeseva One for each language. The company logo of NewGame Software is left out; the Authors box names the company |
| 3 | Picture behind "Please WAIT" and "YOUR TURN" (`start_fon.bmp`) | **Decided:** Abraham Ortelius, map of Europe, 1570 (public domain), only on the "Your turn" page. The original does not show this picture on the New game or country selection pages |
| 4 | Sky background of New game, country selection and the game (`fon_2.gif`) | **Decided:** keep the gradient drawn by the port (`paintSky` in `client/ui/theme.cpp`); no picture needed |
| 5 | Picture behind "Get ready to choose your country" (`sel_player.bmp`) | **Decided:** Caravaggio, *The Cardsharps* (public domain). The port shows this screen when several people share a computer |
| 6 | Relation faces, toolbar icons, large icons (`icons.bmp`) | Toolbar icons: **Tango**; large icons: **Game-icons.net** (2026-12-28). Faces: **Noto Emoji**, ending with a crushed face, not a furious one |
| 7-13 | Music, `1.mid` to `7.mid` | **Decided:** all seven originals, recorded as OGG Vorbis (12.8 MB) and played with SDL3_mixer. `5.mid` is kept in spite of its copyright notice (2026-12-28) |
| 14 | Interface texts | **Decided:** keep all as they are (2026-12-28). Of 475 texts about half are the port's own; about 160 short labels, 42 names and 40 sentences equal or closely follow the original |
| 15 | Battle descriptions | **Decided:** original texts kept unchanged, including the ethnic insults |
| 16 | Help | **Decided:** the port's own text, ten topics in English and Russian, approved 2026-12-28 |

**No importer** for the originals (decided 2026-12-28): their music, battle texts and names are in the port already, and the pictures and icons were replaced by choice.

**Risk of reuse.** The original licence reserves all rights and only allows redistributing the unchanged package. `5.mid` is marked "Copyright (c) 1994 Lee Jackson, All Rights Reserved", so NewGame Software could not license it either. If we find no replacement for that track, I recommend leaving it out and relying on the importer. I will remind you of the risk whenever an item falls back to the original.

## 7. Main risks

| Risk | Response |
|---|---|
| Misread floating-point or AI code | Check against disassembly; compare with the running original |
| Original hard to automate under Wine | Run individual original functions in an emulator, or compare results over many games |
| Native controls differ between systems | Custom drawing for game-specific parts; check every screen on all three systems |
| No Mac or Windows machine for testing here | CI runs the tests on Windows and photographs the start page; you or testers must try the interface by hand |

## 8. Open, not blocking

- Name of the port, if it should differ from the original.
