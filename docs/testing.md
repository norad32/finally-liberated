# Testing

The [Catch2](https://github.com/catchorg/Catch2) tests use synthetic data
and private files under the build directory. They need no copy of the game,
display or audio device. CMake uses an installed Catch2 3.8.1 or newer, or
downloads a pinned version.

## Run the tests

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Use `sanitized` in place of `debug` to run them with AddressSanitizer and
UndefinedBehaviorSanitizer. To run one test, pass its name:

```sh
ctest --preset debug -R 'TileDirection_Should_KeepFacing_If_TargetIsCurrentTile'
```

### Without SDL or FFmpeg

Build the components alone in a separate directory:

```sh
cmake --preset debug -B build/components -DFL_BUILD_GAME=OFF
cmake --build build/components
ctest --test-dir build/components --output-on-failure
```

## Test programs

Build one program with `--target`, then run it directly. For example:

```sh
cmake --build build/components --target battle_tests
./build/components/tests/battle/battle_tests '[combat]'
```

Each test directory lists its sources in `CMakeLists.txt`. The
[battle tests](../tests/battle/CMakeLists.txt) run in three programs:
`battle_tests` for rules, `headless_tests` for whole battles using only the
rules and `battle_session_tests` for running battles with the game. The last
of these, `media_tests` and `game_tests` need the full build.
