# Building

## Requirements

- GCC with C++23 support. CI uses GCC 15.2.
- CMake 4.5.2 or newer
- Ninja and pkg-config
- SDL 3.4 or newer
- FFmpeg development libraries: `libavformat`, `libavcodec` and `libavutil`

### Arch Linux

```sh
sudo pacman -S --needed base-devel ninja sdl3 ffmpeg
```

### Ubuntu 26.04

```sh
sudo apt install g++ ninja-build pkg-config \
    libsdl3-dev libavformat-dev libavcodec-dev libavutil-dev
```

### CMake

Your distribution's CMake may be too old. If `cmake --version` reports less
than 4.5.2, or CMake isn't installed, use an official build:

```sh
curl -LO https://github.com/Kitware/CMake/releases/download/v4.5.2/cmake-4.5.2-linux-x86_64.tar.gz
tar -xzf cmake-4.5.2-linux-x86_64.tar.gz
export PATH="$PWD/cmake-4.5.2-linux-x86_64/bin:$PATH"
```

The last line applies to the current terminal only. See
[cmake.org](https://cmake.org/download/) for newer versions.

## Build

```sh
cmake --preset release
cmake --build --preset release
./build/release/finally-liberated --version
```

Use the same preset name in both commands. Each preset builds into
`build/<preset>/`.

| Preset | Builds |
| --- | --- |
| `release` | Optimised game |
| `debug` | Game and tests with debug symbols |
| `sanitized` | Game and tests with AddressSanitizer and UndefinedBehaviorSanitizer |

To build only the game, without the tests, add `--target finally-liberated`
to the build command.

### Options

| CMake option | Default | Effect |
| --- | --- | --- |
| `BUILD_TESTING` | Off, on in `debug` and `sanitized` | Build the Catch2 tests |
| `FL_BUILD_GAME` | On | Set to `OFF` to build the components without SDL or FFmpeg |
| `FL_LINUX64_SANITIZE` | Off, on in `sanitized` | Enable AddressSanitizer and UndefinedBehaviorSanitizer |

## Packages

Each script builds a package in `build/dist/` and checks its version:

| Package | Command | Needs |
| --- | --- | --- |
| AppImage | `bash packaging/appimage.sh` | `curl`, `make`, `desktop-file-validate` and SDL's build dependencies |
| Arch Linux | `bash packaging/arch.sh` | `makepkg` |
| Ubuntu | `bash packaging/deb.sh` | `dpkg-dev` |

The AppImage script downloads pinned SDL and FFmpeg sources and verifies
their checksums. The [release workflow](../.github/workflows/release.yml)
lists the packages to install for each script.

## VS Code

Open the repository root, install the recommended extensions and choose
**Tasks: Run Task**:

| Task | Variants |
| --- | --- |
| `Build` | `debug`, `sanitized`, `release`, `components`, `all` |
| `Build executable` | `debug`, `sanitized`, `release`, `all` |
| `Build package` | `AppImage`, `pacman`, `deb` |
| `Run tests` | `debug`, `sanitized`, `release`, `components`, `all` |
| `clang-tidy`, `clang-format`, `cmake-format` | `all files` |

**Ctrl+Shift+B** builds `debug`. Test tasks build first. Release tests use
`build/release-tests`, leaving the normal release build without tests.

The formatting tasks edit tracked and new files in place. Tasks look for
tools in `.tools/bin`, then on your `PATH`. `cmake-format` comes from the
Python package `cmakelang` and also needs `PyYAML`.
