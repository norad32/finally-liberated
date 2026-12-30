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

If `cmake --version` fails or reports less than 4.5.2, use Kitware's build:

```sh
curl -LO https://github.com/Kitware/CMake/releases/download/v4.5.2/cmake-4.5.2-linux-x86_64.tar.gz
tar -xzf cmake-4.5.2-linux-x86_64.tar.gz
export PATH="$PWD/cmake-4.5.2-linux-x86_64/bin:$PATH"
```

`export` changes `PATH` for this terminal only. See
[cmake.org](https://cmake.org/download/) for newer versions.

## Build

```sh
cmake --preset release
cmake --build --preset release
./build/release/finally-liberated --version
```

Use the same preset in both commands. Builds go in `build/<preset>/`.

| Preset | Builds |
| --- | --- |
| `release` | Optimised game |
| `debug` | Game and tests with debug symbols |
| `sanitized` | Game and tests with AddressSanitizer and UndefinedBehaviorSanitizer |

Add `--target finally-liberated` to the build command to skip tests.

### Options

| CMake option | Default | Effect |
| --- | --- | --- |
| `BUILD_TESTING` | Off, on in `debug` and `sanitized` | Build the Catch2 tests |
| `FL_BUILD_GAME` | On | Set to `OFF` to build the components without SDL or FFmpeg |
| `FL_LINUX64_SANITIZE` | Off, on in `sanitized` | Enable AddressSanitizer and UndefinedBehaviorSanitizer |

## Packages

Each script builds into `build/dist/` and checks the package version.

| Package | Command | Needs |
| --- | --- | --- |
| AppImage | `bash packaging/appimage.sh` | `curl`, `make`, `desktop-file-validate` and SDL's build dependencies |
| Arch Linux | `bash packaging/arch.sh` | `makepkg` |
| Ubuntu | `bash packaging/deb.sh` | `dpkg-dev` |

The AppImage script verifies checksums for its pinned SDL and FFmpeg downloads. See the [release workflow](../.github/workflows/release.yml) for build dependencies.

## VS Code

| Task | Variants |
| --- | --- |
| `Build` | `debug`, `sanitized`, `release`, `components`, `all` |
| `Build executable` | `debug`, `sanitized`, `release`, `all` |
| `Build package` | `AppImage`, `pacman`, `deb` |
| `Run tests` | `debug`, `sanitized`, `release`, `components`, `all` |
| `clang-tidy`, `clang-format`, `cmake-format` | `all files` |
