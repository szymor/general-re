# Packages and CI

Every push to GitHub starts `.github/workflows/build.yml`, except pushes that change only `docs/`. On Linux, and if asked on the other systems, it builds the game, runs all tests, makes the package, unpacks it into a folder with a Russian name, starts the game and photographs the screen. The packages and pictures are at the bottom of the page of each run, for 90 days unless the repository's settings say otherwise.

| Package | Runs on |
|---|---|
| `general-linux-x86_64.tar.gz` | Linux with glibc 2.36 or newer and GTK 3 |
| `general-windows-x86_64.zip` | Windows 10 (1903) or newer, 64 bit |
| `general-macos.zip` | macOS 11 or newer, Apple and Intel processors |
| `general-server-linux-x86_64.tar.gz` | Linux with glibc 2.36 or newer, see [server](server.md) |

The programs contain fixed versions of their libraries, built by `packaging/dependencies/CMakeLists.txt` and checked against known checksums. GitHub keeps the built libraries until that folder changes. **Watch for security updates of OpenSSL**: change its version and checksum there.

**Windows and macOS** run only for tags and when started by hand, so that development does not wait for them (owner's decision, 2026-12-28). Start them before a release, and after changes to the window, the network or the build:

```bash
gh workflow run build.yml --ref ci
```

GitHub accepts this command only once the workflow is on `master` too. A minute on macOS costs a private repository about ten times as much as one on Linux.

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

- On macOS, that the title bar stays within reach on small screens; checked on Windows (2026-12-28).
- The Intel half of the macOS program: it is built, but only the Apple half is started.
- Windows 10 and macOS 11 to 14; high-density screens; sound on real speakers.
- Anything in the interface beyond the start page on Windows and macOS.
