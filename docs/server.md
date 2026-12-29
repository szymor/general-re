# Running a server

One server can hold many games. Players only connect to it, so nobody needs to change a router at home. The server itself needs an address that players can reach, for example a rented virtual server (VPS). IPv4, IPv6 or both will do.

These steps are for Linux with systemd, on a 64-bit PC processor.

## 1. Install

There are two ways. Both put the program into `/usr/local/bin` and the service file into `/usr/local/lib/systemd/system`.

### The ready package

`general-server-linux-x86_64.tar.gz` runs on systems with glibc 2.36 or newer, for example Debian 12 and Ubuntu 23.04 or later (`ldd --version` shows the number). It contains OpenSSL, so updates of the system do not reach it: install a new package from time to time.

Copy it to the server and unpack it there:

```bash
sudo tar -xzf general-server-linux-x86_64.tar.gz -C /usr/local --strip-components=1 --no-same-owner --no-overwrite-dir
```

### Build it on the server

It then uses the system's OpenSSL and gets its updates. Needs CMake 3.24, a C++20 compiler, Ninja, Lua 5.4 and OpenSSL 3 or newer, with development files. CMake downloads Asio (only its source, checked against a known checksum).

- Debian 12, Ubuntu 23.04 or later: `sudo apt install cmake ninja-build g++ git liblua5.4-dev libssl-dev`
- Arch: `sudo pacman -S cmake ninja gcc git lua54 openssl`

In the folder of the source code:

```bash
cmake -B build-server -G Ninja -DGENERAL_BUILD_CLIENT=OFF -DGENERAL_BUILD_TESTS=OFF
```

```bash
cmake --build build-server
```

```bash
sudo cmake --install build-server --component server
```

## 2. Start

```bash
sudo systemctl daemon-reload && sudo systemctl enable --now general-server
```

The service runs under a user of its own without any rights, and can write only to `/var/lib/general`.

## 3. Open the port

The server uses **TCP port 24545**. Open it in the system's firewall, and also in your provider's, if there is one. For example:

```bash
sudo ufw allow 24545/tcp
```

Check that it is listening:

```bash
sudo ss -tlnp 'sport = :24545'
```

## 4. Tell the players

```bash
sudo journalctl -u general-server | grep "players connect"
```

This prints `HOST:24545#` and the fingerprint of the server's key. Replace `HOST` with the server's name or address and send the whole line to the players, by a way they trust. They paste it into *Network game → Address of the server*. An IPv6 address needs brackets: `[2001:db8::7]:24545#…`.

The part after `#` is optional, but with it even the first connection is safe from somebody pretending to be your server. Without it, the program accepts the key it meets first and warns if it ever changes.

To suggest your server to everybody who gets the game from you, build the game with `-DGENERAL_DEFAULT_SERVER="HOST:24545#FINGERPRINT"`. Then keep a safe copy of the server's data folder: with a new key, the game warns the players and asks whether they trust it.

## The official server

The game suggests `vps-c44a76f3.vps.ovh.net:24545#5r0ElX6y0Y5R5dPf_Wa39PxOg2bX7P3K6T3QqdIQhdc` unless it is built with another address. The server was installed there from the ready package on 29 December 2026, with the usual options. If its `key.pem` is ever lost or replaced, the new fingerprint has to go into `CMakeLists.txt`. Players with an older version of the game are warned and asked whether they trust the new key; a version that knows it does not ask.

The page *Network game* shows only the name of the server; the game knows its fingerprint, so that already the first connection is checked. The button *Official server* brings the address back after a player has used another one.

## Options

`general-server --help` lists all of them. To change them for the service:

```bash
sudo systemctl edit general-server
```

Enter, for example:

```
[Service]
ExecStart=
ExecStart=/usr/local/bin/general-server --data /var/lib/general --name "Our server" --message "Games on Fridays at 20:00"
```

```bash
sudo systemctl restart general-server
```

Restarting does no harm: running games are saved, including this year's orders, and the players' programs reconnect by themselves. Only waiting rooms that have not started are lost.

**Computer players.** `--scripts FOLDER` adds your own Lua scripts ([how to write them](ai-api.md)). The service cannot read home folders, so put them into, for example, `/usr/local/share/general/scripts`.

## Looking after it

| Topic | |
|---|---|
| Log | `journalctl -u general-server`. It contains players' addresses and events of rooms, but no conversations or passwords. The settings of your journal decide how long it is kept |
| Backup | The folder `/var/lib/general`. `key.pem` is the server's identity: whoever has it can pretend to be your server, and without it players are warned about a changed key. `room-*.save` are the games |
| Updates | Install the new package or build again, then restart. Players need the same version of the protocol; the program tells them if it differs. If a new version cannot read a saved game, it says so in the log and leaves the file alone |
| Old games | Removed when nobody has been connected for 15 minutes, counted again after a restart; finished ones after an hour without players |
| Removing | `sudo systemctl disable --now general-server`, then delete the program, the service file and `/var/lib/general` |

**What you can see.** Whoever runs the server can see everything in the games, including hidden information and conversations while they last. If you play yourself, the others have to trust you.

## Without systemd

```bash
./build-server/server/general-server --data ~/general-data
```

`Ctrl+C` stops it and saves all games.

## If players cannot connect

| Message or sign | Likely cause |
|---|---|
| *There is no connection*, after some time | The port is closed in a firewall, or the address is wrong |
| *There is no connection*, at once | The server is not running, or uses another port |
| *Another version of the game* | Update the server or the player's program |
| *Too many connections from your address* | More than 10 players behind one address: raise `--connections-per-address` |
| *Different key than expected* | `key.pem` was lost or replaced. If that was you, the players can accept the new key |
