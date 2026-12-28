# Packages and CI

Every push to GitHub starts `.github/workflows/build.yml`, except pushes that change only `docs/`. On each system it builds the game, runs all tests, makes the package, unpacks it into a folder with a Russian name, starts the game and photographs the screen. The packages and pictures are at the bottom of the page of each run, for 90 days unless the repository's settings say otherwise.

| Package | Runs on |
|---|---|
| `general-linux-x86_64.tar.gz` | Linux with glibc 2.36 or newer and GTK 3 |
| `general-windows-x86_64.zip` | Windows 10 (1903) or newer, 64 bit |
| `general-macos.zip` | macOS 11 or newer, Apple and Intel processors |
| `general-server-linux-x86_64.tar.gz` | Linux with glibc 2.36 or newer, see [server](server.md) |

The programs contain fixed versions of their libraries, built by `packaging/dependencies/CMakeLists.txt` and checked against known checksums. GitHub keeps the built libraries until that folder changes. **Watch for security updates of OpenSSL**: change its version and checksum there.

macOS runs only for `master`, tags, branches whose names begin with `ci`, and runs started by hand, because a private repository pays about ten times as much for its minutes.

If macOS is cancelled with "The job was not acquired by Runner", GitHub had no free machine: choose *Re-run failed jobs*.

## Make a release

```bash
git tag v2026.12 && git push origin v2026.12
```

This makes a **draft** with all packages. Look at it on GitHub under *Releases* and publish it there. Before the repository or a release becomes public, read the lines marked "Not free" in `ASSETS.md`.

## Make a package on your own computer

It will run only on systems as new as yours.

```bash
cmake -S packaging/dependencies -B build-dependencies -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PWD/dependencies"
```

```bash
cmake --build build-dependencies
```

```bash
cmake -B build-package -G Ninja -DCMAKE_BUILD_TYPE=Release -DGENERAL_DEPENDENCIES="$PWD/dependencies"
```

```bash
cmake --build build-package && (cd build-package && cpack)
```

## Not checked

- The Intel half of the macOS program: it is built, but only the Apple half is started.
- Windows 10 and macOS 11 to 14; high-density screens; sound on real speakers.
- Anything in the interface beyond the start page on Windows and macOS.
