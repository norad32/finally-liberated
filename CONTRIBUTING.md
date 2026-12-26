# Contributing

## Report a bug

1. [Search the issues](https://github.com/norad32/finally-liberated/issues?q=is%3Aissue), including closed ones. Original behaviour that was kept on purpose is there too.
2. [Fill in the bug form](https://github.com/norad32/finally-liberated/issues/new?template=bug_report.yml), with one bug per issue.

| Field | What to write |
| --- | --- |
| Title | What goes wrong, in one short sentence |
| Problem | What happens and when |
| Steps | The shortest way to see it, starting from a menu or an attached save |
| Expected | What should happen instead. Quote the manual if it says so. |
| Original game | Whether the Windows game does the same, if you can check |
| Version | The output of `finally-liberated --version`, and your distribution |
| Evidence | Screenshots, terminal messages and a [save](docs/playing.md#saves) from just before the problem, as a ZIP file |

Report what you saw, and say so if you are guessing or can't repeat it.
Don't attach files from the original game.

A good report looks like this:

> **Undo can put two units on the same tile**
>
> **Problem:** You can still undo a unit's move after moving another unit. If
> the second unit has taken the first one's old tile, both end up there.
>
> **Steps:**
>
> 1. Move unit A.
> 2. Move unit B to the tile A came from.
> 3. Select A and click Undo.
>
> **Expected:** Selecting another unit ends the chance to undo.
>
> **Original game:** No. Undo has no effect once another unit has been selected.

### What happens next

New reports are `unconfirmed` until someone has reproduced them. Each confirmed
bug gets two labels:

- **Origin:** `original` if the Windows game has the bug too, `port` if only Finally Liberated does
- **Area:** `battle`, `ai`, `campaign`, `saves` or `interface`

| Result | On GitHub |
| --- | --- |
| Will be fixed | Open, with the version as its milestone |
| Fixed | Closed as completed |
| Original behaviour that stays | Closed as not planned, `kept`, with the reason |
| Not a bug | Closed as not planned, `invalid`, with the reason |

## Change the code

1. [Build](docs/building.md) the `debug` preset.
2. Read the [architecture overview](docs/architecture.md) to find the right library.
3. Add a [test](docs/testing.md) for the behaviour you change.
4. Run `clang-format` on the files you changed, then build and [run the tests](docs/testing.md#run-the-tests) with `debug` and `sanitized`.
5. Add changes that players notice to `Unreleased` in the [changelog](CHANGELOG.md). End each bug fix with a link to its issue:

   ```markdown
   - Units can no longer end up on the same tile after Undo. ([#12](https://github.com/norad32/finally-liberated/issues/12))
   ```

   If the Windows game has the bug too, write `([#12](…), original)`.
6. Open a pull request that covers one topic and explains how you tested it. Write `Fixes #12` in its description to link the bug. GitHub closes the issue once the fix reaches `main`.

### Style

- `.clang-format`, `.clang-tidy` and `.cmake-format.yaml` define the code style. The [VS Code tasks](docs/building.md#vs-code) run all three tools.
- Compiler warnings are errors.
- In workflows, pin each action to a full commit SHA and put its version in a comment.

By contributing, you agree to license your work under the
[Apache License 2.0](LICENSE).
