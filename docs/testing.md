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

## Battle coverage

Use gcovr 8.9 and matching versions of `clang++`, `llvm-profdata` and
`llvm-cov`, with Clang's profiling runtime installed. From the project root:

```sh
cmake --preset battle-coverage
cmake --build --preset battle-coverage
build=build/battle-coverage
profiles="$build/profiles"
mkdir -p "$profiles"
(
    for test in battle_tests headless/headless_tests battle_session_tests; do
        LLVM_PROFILE_FILE="$profiles/${test##*/}.profraw" "$build/tests/battle/$test" || exit 1
    done
) &&
gcovr --llvm-profdata-executable llvm-profdata \
    --llvm-cov-binary "$build/libfl_battle.a" \
    --llvm-cov-binary="-object=$build/libfl_game.a" \
    --filter src/battle/ --filter inc/fl/battle/ \
    --html-details "$build/battle.html" --print-summary "$profiles"
```

Each test program replaces its own profile. Run all three successfully
before reading the report. The production archives include objects that
no test links. Open `build/battle-coverage/battle.html` to inspect individual
conditions. Add `--fail-under-line 100 --fail-under-branch 100` to require
full coverage.

For Clang's own source line and branch counts, use the same profiles:

```sh
llvm-profdata merge -sparse "$profiles"/*.profraw -o "$build/battle.profdata"
llvm-cov report "$build/libfl_battle.a" -object "$build/libfl_game.a" \
    -instr-profile "$build/battle.profdata" -sources src/battle inc/fl/battle
```
