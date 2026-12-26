# Contributing

## Report a bug

[Open an issue](https://github.com/norad32/finally-liberated/issues) with:

- The output of `finally-liberated --version` and your distribution
- The steps to reproduce it and any messages in the terminal
- For gameplay, whether the original Windows game does the same
- A save from just before the problem, if you have one

## Change the code

1. [Build](docs/building.md) the `debug` preset.
2. Read the [architecture overview](docs/architecture.md) to find the right library.
3. Add a [test](docs/testing.md) for the behaviour you change.
4. Run `clang-format` on the files you changed, then build and [run the tests](docs/testing.md#run-the-tests) with `debug` and `sanitized`.
5. Add changes that players notice to `Unreleased` in the [changelog](CHANGELOG.md).
6. Open a pull request that covers one topic and explains how you tested it.

### Style

- `.clang-format`, `.clang-tidy` and `.cmake-format.yaml` define the code style. The [VS Code tasks](docs/building.md#vs-code) run all three tools.
- Compiler warnings are errors.
- In workflows, pin each action to a full commit SHA and put its version in a comment.

By contributing, you agree to license your work under the
[Apache License 2.0](LICENSE).
