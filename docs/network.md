# Network play

Status: implemented, with the recommended choice in every row of section 1. How to run a server: [server.md](server.md).

One public server runs the games. Players only connect outwards to it, so they can be behind NAT, and use IPv4 or IPv6.

## 1. Your decisions

I recommend the first choice in each row and have written the rest of this document for it.

| # | Question | Recommendation | Alternative |
|---|---|---|---|
| A | How does a player know the server is genuine? | The server makes its own key. The program remembers it at the first connection and warns if it changes, like SSH. Needs no domain name and works the same on all systems | Public certificates (Let's Encrypt). Needs a domain name, renewal, and separate handling of each system's certificate store |
| B | Time runs out while a player is connected | The orders given so far stand and the turn ends. The original's program does this | The computer plays the turn, as the original's *help* says |
| C | A player is absent | The computer plays until the player returns | It keeps the country for good, as in the original |
| D | Continue old games | Rooms are kept on the server and continue there | Also let a host upload a saved game. A saved game holds every player's secrets and can be edited |
| E | Rating of players | Left out: without accounts it could be faked. The final score is shown | Accounts, which you decided against |
| F | Chat | In rooms only | Also a public chat for the whole server, which somebody would have to moderate |
| G | Libraries | Asio (network) and OpenSSL (encryption) | Own socket code and Mbed TLS: fewer dependencies, more code of ours to get wrong |

## 2. How the original worked

Found in the program (4.5h) unless noted.

| Topic | Original | Port |
|---|---|---|
| Countries | Assigned at random; players do not choose `0x5179d0` | Same |
| *Not neighbours* | Ignored below 10 countries, and below 15 if combined with *not in corner* | Same |
| *Not in corner* | Ignored with fewer than 5 computer players | Same; a round world has no corners |
| *At least 3 neighbours*, *random number of countries* | Up to 10 maps are made until every country has 3 neighbours; otherwise the last one is used `0x5203bc`. The random number is 10 to 20 `0x5162b3` | Same |
| Map size | Always 100 × 100 `0x516302` | 50 to 100, chosen by the host |
| Turn length | 0 to 10 minutes, 3 unless changed; 0 means no limit. At the end the program presses *Next* `0x52d272` | Decision B |
| Map | Whole map only in Training `0x525817`; network games are always Normal `0x5224f7`, `0x522743` | The server sends only a player's own land and that of the neighbours |
| Who plays which country | Secret on the screen: the lists `0x511aec`, `0x52d18c` and the chat `0x513b60` show nicknames only. When a player's country is destroyed, everybody reads the nickname `0x5050d4`. The readme calls guessing part of the game | Same, but the server does not even send it. The host can show it from the start |
| Faces | Hidden, because only the host had the right values (readme) | Shown, since the server knows them |
| Cheating | The program looked for cheat tools and scrambled the game | Not needed: the server checks every order |

## 3. A game from start to end

1. The player enters a server address and a nickname, and sees the list of rooms.
2. They create a room or join one, with a password if it has one.
3. In the waiting room the players chat and mark themselves ready. The host sets the options and starts. Free countries are played by the computer.
4. The server creates the map and assigns the countries.
5. Everyone gives orders at the same time. *Next* ends a turn; it can be taken back while others are still busy. *Pass* lets the computer play the turn.
6. When all have finished, or time is up, the server plays the computer countries, processes the year, saves the room, and sends each player their own report.
7. At the end everyone gets the result, the whole map and the graphs of all countries.

**Host.** Whoever created the room. The host sets options before the start, may change the turn length, remove players and end the game. If the host is gone for 5 minutes, the player who has been in the room longest takes over.

**Room options.** Name, password, number of players, map size and shape (round, or square as in the original), countries, placement (section 2), turn length (none, or 1 to 60 minutes), computer players (from the scripts installed by the operator), *die after move*, *winner gets the people*, *show who plays which country* (off unless chosen). Network games follow the rules of Normal. They do not enter the Hall of Fame.

Placement conditions that a map cannot meet are dropped one after another, as if they were not set.

**Waiting rooms** exist only while somebody is in them. Who loses the connection there is dropped after 2 minutes. They are not saved.

### Absence

| Situation | What happens |
|---|---|
| Connection lost | The country stays the player's. The program reconnects by itself with the token |
| Not back when the turn ends | The computer plays this year, in addition to orders already given |
| No turn limit | The others wait 2 minutes, then as above |
| Still absent in later years | Nobody waits; the computer plays |
| The player returns | They take over at once. If the computer has not played this year yet, they can still give orders |
| *Leave the game* | Like a lost connection, but nobody waits. *Return to the game* works as long as the game runs |
| No player whose country still exists is connected | The game pauses. Whoever returns first waits for the others as after a lost connection |
| Nobody at all is connected for 15 minutes | The room is deleted. After a restart of the server the 15 minutes begin again |
| Removed by the host | The computer keeps the country; the token no longer works |
| Country destroyed | The player may stay and chat, and still sees who fought whom |

A **token** is a random 128-bit number given out on joining. The program stores it; the server stores only its hash. It also works from another connection, and then replaces the old one. The program remembers one place at a time, and asks before giving it up for another room.

## 4. What the server sends to whom

This is the main protection against cheating: what is not sent cannot be read.

| Information | Owner | Neighbour | Others |
|---|---|---|---|
| Land on the map, area, population | yes | yes | no |
| Attitude (face) towards the viewer | – | yes | no |
| Whether a country still exists, and its name | yes | yes | yes |
| Name of the ruler, and whether a human plays it | yes | once destroyed, or if the host chose so | the same |
| Peasants, scientists and soldiers separately, money, grain, sciences | yes | no | no |
| Generals and their orders, armies | yes | no | no |
| Who fought whom; destroyed countries | yes | yes | yes |
| Course and result of a battle | both sides | no | no |
| Graphs of all countries, the whole map | after the game | after the game | after the game |
| Who has finished the turn | yes | yes | yes |

A player's country is left out of `RoomState` under the same conditions. If the host removes a player, the others see only that the player has gone; that country then counts as a computer's.

**Never sent before the end:** the random number generator (it would reveal the future), the age at which a general will die, the computer's personalities, scripts and memory, and the map's hidden parts. The death age and the generator are secret even about a player's own country.

A battle's report necessarily shows both armies to both sides, as in the original, and the name of the enemy general.

Details that follow from the present code:

- `BattleStarted` is public, but carries both armies. Others get it with the two countries only.
- The engine derives the population from peasants, scientists and soldiers. A view of a neighbour carries only the sum.
- The map before the last year, which the program uses to show changes, is filtered like the current one.

## 5. Connection

- **TLS 1.3 over TCP**, default port **24545**, which the operator can change.
- The server listens on IPv4 and IPv6 with separate sockets. The program looks up both, starts with IPv6, tries IPv4 as well after 250 ms, and keeps whichever connects first.
- An address is `name`, `name:port`, `1.2.3.4:port` or `[2001:db8::1]:port`. The server prints its fingerprint, and `address#fingerprint` lets the operator hand out both together. Then even the first connection is verified.
- Each side sends a ping after 20 seconds of silence. After 60 seconds without any message the connection counts as lost.

### Messages

```
length   4 bytes   of type and content
type     1 byte
content  integers little-endian, text as 2-byte length and UTF-8
```

A message with a wrong length, an unknown type, extra bytes, invalid UTF-8 or an impossible value ends the connection. Clients may send at most 4 KB per message, the server 256 KB. In ten simulated games with 20 countries on the largest map, the maps and events of one report took at most 26 KB without compression. The complete history takes at most about 80 KB.

**From the client**

| Message | Content |
|---|---|
| Hello | protocol version, program version |
| ListRooms | – |
| CreateRoom | nickname, options, password |
| JoinRoom | room, nickname, password |
| Rejoin | room, token |
| LeaveRoom | – |
| Ready | yes or no (waiting room) |
| SetOptions, StartGame, RemovePlayer, SetTurnLength, EndGame | host only |
| Orders | year, number of the first order, up to 64 orders (the engine's `Order`, or a general's name) |
| EndTurn | year, yes or no |
| Pass | year |
| Chat | text, at most 300 characters |
| RequestView | – |
| Ping, Pong | – |

**From the server**

| Message | Content |
|---|---|
| Welcome | protocol version, server name and message, limits |
| Refused | which message, reason (a number that the client translates) |
| RoomList | per room: name, year or waiting, players, options, password yes or no |
| Joined | room, player number, token |
| RoomState | options, players, host, who is ready, connected or absent |
| View | everything section 4 allows this player, and the last year's events |
| OrdersDone | number of the last order carried out, checksum of the player's own country |
| TurnState | year, seconds left, who has finished |
| Chat | sender, text |
| GameOver | result, scores, complete history, whole map |
| Closing | reason, for example a restart |
| Ping, Pong | – |

Versions must match exactly for now. If they differ, the server says which one it needs.

### Orders

1. The program carries out an order at once on its own copy, so the window reacts without delay, and sends it. Dragging a slider sends only the latest value, at most ten times a second.
2. The server checks and carries it out with the same engine code as in local games. An order with the wrong year is ignored.
3. *OrdersDone* contains a checksum. It leaves out what the program does not know, such as the death ages of generals. Nothing else about an order depends on chance, so the program can predict every result. If it differs from the program's own, the program asks for a *View* and shows that. **The server is always right.** This also covers rounding, because `long double` has fewer digits on Windows than on Linux.

## 6. Protection of the server

| Threat | Limit (operator can change it) |
|---|---|
| Many connections | 500 in total; 10 per IPv4 address or IPv6 /64 network |
| Slow or silent clients | 10 s for encryption and *Hello*; 60 s silence; 1 MB of unsent data, then disconnected |
| Floods | 50 messages per second (short bursts of 200); chat 5 per 10 seconds |
| Guessing passwords and tokens | 5 wrong attempts per minute and address |
| Many rooms | 100 in total, 3 per address; finished games close after 1 hour without players |
| Computing time | Years are processed in a few worker threads, one at a time per room; a computer player has 2 s per turn |
| Malicious names and text | Length limits, no control characters; shown as plain text only |
| Scripts | Only the operator can install them |

Room passwords are stored only as salted scrypt hashes. The log contains addresses and room events for abuse handling, but no chat, passwords or tokens. The operator chooses how long to keep it.

**What this does not prevent:** players who share a room can still tell each other secrets, and anyone may use any free nickname, because there are no accounts.

## 7. Running a server

`general-server` is a separate program without a window: one process, one port, one data folder.

```bash
general-server --data /var/lib/general --port 24545
```

- Each room is one file, written completely before it replaces the old one: at the start, after every year, and when the server is stopped normally.
- After a crash the current year's orders are lost, but no finished year.
- On stopping, the server tells everyone; the programs reconnect by themselves.
- A systemd unit without root rights and a [guide](server.md) are included. The server is built and tested on Linux; it will probably also work elsewhere.

## 8. Structure of the code

| Part | Content |
|---|---|
| `net/` | Messages, the view of one player, TLS connection. Used by both sides, no window and no rooms |
| `server/` | Rooms, turns, limits, saving; `main` |
| `client/core` | Connection to a server, behind the same interface as the local game |
| `client/ui` | Server and room pages, waiting room, chat tab, list of players, countdown |

The engine needs no new rules. The existing pages work on a view because it has the form of a `GameState` with the secrets left empty.

## 9. Steps and tests

All five steps are done. The tests are `tests/net_test.cpp` and `tests/server_test.cpp`; they also pass with memory checking, the server tests with thread checking too. Not tried yet: real NAT, Windows, macOS, and the guide on a system other than Arch Linux.

| Step | Done when |
|---|---|
| 1. Messages and views | A test compares views of whole games with section 4 and fails if any secret changes a view. Random and damaged messages do no harm (with memory checking) |
| 2. Server | Simulated players finish whole games with the same result as a local game with the same orders |
| 3. Absence, limits, saving | Tests cut, delay and split connections, stop and restart the server in the middle of a year, and exceed every limit |
| 4. Client | I play a game with several windows, over IPv4 and IPv6, in both languages |
| 5. Documents and service file | A server can be set up with the guide alone |

**Gate at the end:** you put a server on your VPS and play with someone. I cannot test real NAT, Windows or macOS here.
