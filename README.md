<div align="center">

<img src="docs/images/logo.png" alt="Finally Liberated" width="720">
<br><br>

An open-source C++23 reimplementation of *Final Liberation: Warhammer Epic 40,000* (1997) for Linux.<br>
Requires the original game files.

[![Linux CI](https://img.shields.io/github/actions/workflow/status/norad32/finally-liberated/ci.yml?style=flat-square&logo=githubactions&logoColor=white&label=Linux%20CI&labelColor=20252b)](https://github.com/norad32/finally-liberated/actions/workflows/ci.yml)
[![Workflow checks](https://img.shields.io/github/actions/workflow/status/norad32/finally-liberated/workflows.yml?style=flat-square&logo=githubactions&logoColor=white&label=Workflow%20checks&labelColor=20252b)](https://github.com/norad32/finally-liberated/actions/workflows/workflows.yml)
[![Linux release](https://img.shields.io/github/actions/workflow/status/norad32/finally-liberated/release.yml?style=flat-square&logo=githubactions&logoColor=white&label=Linux%20release&labelColor=20252b)](https://github.com/norad32/finally-liberated/actions/workflows/release.yml)<br>
[![C++23](https://img.shields.io/badge/C%2B%2B-23-3f6ea8?style=flat-square&logo=cplusplus&logoColor=white&labelColor=20252b)](docs/building.md)
[![Linux x86-64](https://img.shields.io/badge/Linux-x86--64-3f6ea8?style=flat-square&logo=linux&logoColor=white&labelColor=20252b)](#install)
[![License: Apache 2.0](https://img.shields.io/badge/license-Apache--2.0-bc9048?style=flat-square&labelColor=20252b)](LICENSE)

[**Install**](#install) · [**Play**](#play) · [**Build**](#build-from-source) · [**Documentation**](#documentation) · [**Contribute**](CONTRIBUTING.md)

</div>

## Install

Download a package and `SHA256SUMS` from
[Releases](https://github.com/norad32/finally-liberated/releases).
In the download directory, check that your file reports `OK`:

```sh
sha256sum --check --ignore-missing SHA256SUMS
```

Then run the command for your system:

| System | Command |
| --- | --- |
| **Arch Linux** | `sudo pacman -U ./finally-liberated-*-x86_64.pkg.tar.zst` |
| **Ubuntu 26.04** | `sudo apt install ./finally-liberated_*_amd64.deb` |
| **AppImage** | `chmod +x ./finally-liberated-*-x86_64.AppImage` |

The AppImage includes SDL and the video decoders. It needs a distribution
at least as recent as Ubuntu 26.04.

## Play

Choose **Finally Liberated** from the Games menu, run `finally-liberated`
or open the AppImage. The game looks for your original
installation in common GOG, Wine and Steam locations. It creates a separate
folder for saves and options, normally `~/.local/share/finally-liberated`.

If the files are elsewhere, point the game at the folder containing `BIN`, `DAT`
and `VIDEO`:

```sh
FINALLY_LIBERATED_DATA="/path/to/Final Liberation" finally-liberated
```

For the AppImage, replace `finally-liberated` with the path to the file.

The [player guide](docs/playing.md) covers the search order, custom paths,
original saves, options and troubleshooting.

## Build from source

You need GCC with C++23 support, CMake 4.5.2 or newer, Ninja, pkg-config,
SDL 3.4 or newer and the FFmpeg development libraries.

```sh
git clone https://github.com/norad32/finally-liberated.git
cd finally-liberated
cmake --preset release
cmake --build --preset release
./build/release/finally-liberated --version
```

See [Building](docs/building.md) for distribution packages, debug and
sanitizer presets, and VS Code tasks.

## Documentation

| Play | Develop |
| --- | --- |
| [Player guide](docs/playing.md) | [Building](docs/building.md) |
| [Game modes](docs/game-modes.md) | [Testing](docs/testing.md) |
| [Keyboard shortcuts](docs/keyboard-shortcuts.md) | [Architecture](docs/architecture.md) |
| [Unit stats](docs/unit-stats.md) | [Releasing](docs/releasing.md) |
| [Changelog](CHANGELOG.md) | [Bugs](docs/bugs.md) |

## Contributing

Bug reports and pull requests are welcome. See [CONTRIBUTING](CONTRIBUTING.md)
for what to include.

## License and credits

Copyright 2026 norad32. The project's original work is licensed under the
[Apache License 2.0](LICENSE). See [NOTICE](NOTICE) for attribution. The license
grants no rights to third-party intellectual property.

Built with [SDL](https://libsdl.org), [FFmpeg](https://ffmpeg.org) and
[Catch2](https://github.com/catchorg/Catch2). Music resampling uses filter
coefficients from [Wine](https://github.com/wine-mirror/wine/blob/wine-11.23/dlls/dsound/fir.h).

### Rights and trademarks

Finally Liberated is an unofficial fan project. It is not affiliated with,
sponsored by, or endorsed by Games Workshop Limited, Holistic Design,
Strategic Simulations, GOG, SNEG, or any other rights holder.

Warhammer and Warhammer 40,000 are trademarks of Games Workshop Limited. All
other trademarks belong to their respective owners. Game and company names are
used to identify the work, credit its creators, and describe compatibility.

All rights in the original *Final Liberation* game, including its code, artwork,
text, music, sound recordings, and cinematics, remain with their respective owners.
