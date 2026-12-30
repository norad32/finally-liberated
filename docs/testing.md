# Testing

CMake uses [Catch2](https://github.com/catchorg/Catch2) 3.8.1 or newer if installed. Otherwise it downloads the pinned version.

## Run the tests

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Replace `debug` with `sanitized` throughout for AddressSanitizer and UndefinedBehaviorSanitizer. To rerun one test:

```sh
ctest --preset debug -R 'TileDirection_Should_KeepFacing_If_TargetIsCurrentTile'
```

### Without SDL or FFmpeg

Turn off `FL_BUILD_GAME` in a separate build directory:

```sh
cmake --preset debug -B build/components -DFL_BUILD_GAME=OFF
cmake --build build/components
ctest --test-dir build/components --output-on-failure
```

## Test programs

To build one program and run its combat tests:

```sh
cmake --build build/components --target battle_tests
./build/components/tests/battle/battle_tests '[combat]'
```

Each test directory lists its sources in `CMakeLists.txt`. The
[battle tests](../tests/battle/CMakeLists.txt) use three programs:

| Program | What it tests | Build |
| --- | --- | --- |
| `battle_tests` | Individual battle rules | Components or full game |
| `headless_tests` | Whole battles between computer armies using only the rules | Components or full game |
| `battle_session_tests` | Battles running in a game session | Full game |

`media_tests` and `game_tests` also need the full build.
