# Packages and CI

Every push to GitHub starts `.github/workflows/build.yml`, except pushes that change only `docs/`. On Linux and Windows it builds the game, runs all tests, makes the package, unpacks it into a folder with a Russian name, starts the game and photographs the screen. The packages and pictures are at the bottom of the page of each run, for 90 days unless the repository's settings say otherwise.

| Package | Runs on |
|---|---|
| `general-linux-x86_64.tar.gz` | Linux with glibc 2.36 or newer and GTK 3 |
| `general-windows-x86_64.zip` | Windows 10 (1903) or newer, 64 bit |
| `general-server-linux-x86_64.tar.gz` | Linux with glibc 2.36 or newer, see [server](server.md) |

The programs contain fixed versions of their libraries, built by `packaging/dependencies/CMakeLists.txt` and checked against known checksums. GitHub keeps the built libraries until that folder changes. **Watch for security updates of OpenSSL**: change its version and checksum there.

Both systems are built for every push. macOS was taken out on 2026-12-29 (owner's decision), because GitHub often had no free Mac and that held up every release; see [macOS](#macos). A newer push to the same branch cancels a build that is still running. A build can also be started by hand, for example after a change to `docs/` only, because the server's package contains its guide:

```bash
gh workflow run build.yml --ref master
```

The repository is public, so GitHub charges nothing for these builds.

## The public release

When both builds of a push to `master` have passed, the last job replaces the release [Latest build](https://github.com/szymor/general-re/releases/latest) with the new packages (owner's decision, 2026-12-29). So every such push reaches the players. There is only one release: the old one is removed, with its tag `latest`, as soon as the new one is complete. If a build or the upload fails, the old one stays. Other branches are built, but not released.

The links in the README always lead to the newest packages. Anybody can download them. Some of the contents are not free: see the lines marked "Not free" in `ASSETS.md`.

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

### macOS

The same commands make `general-macos.zip` on a Mac with macOS 11 or newer. They need Apple's command line tools (`xcode-select --install`), CMake and Ninja. The program is made for the processor of that Mac; for both kinds, add `"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0` to the first and the third command. The program is not signed by a registered developer. If macOS refuses to open it, go to *System Settings → Privacy & Security* and choose *Open Anyway*.

Nothing checks changes on macOS any more. The last version that passed all tests there is `b4fdf38` (2026-12-29). The job that did it is in the history of `build.yml`, up to `9c32158`.

## Not checked

- On macOS, that the title bar stays within reach on small screens; checked on Windows (2026-12-28).
- The Intel half of the macOS program: it is built, but only the Apple half is started.
- Windows 10 and macOS 11 to 14; high-density screens; sound on real speakers.
- Anything in the interface beyond the start page on Windows and macOS.
