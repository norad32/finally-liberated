<!--
Choose the current release branch as the base, for example release/v0.2.0, not main.
For a release into main, leave the description blank. The release workflow adds the
changelog automatically. Keep any issue links outside the release notes. See docs/releasing.md.
Keep one topic per pull request. The title says what it does,
for example "Stop Undo from stacking two units".
Texts in these comments aren't shown, so you can leave them in.
-->

## Why

<!-- The problem this solves. Link its issue, for example #12. -->

## Changes

<!--
What players will notice, then how it works. Where should a reviewer look first?
Mention what is still missing. For visible changes, add pictures from before and after.
-->

## Original game

<!--
How the Windows game behaves here, and how you know: played it, manual, or a save.
Say so if you differ from it on purpose. If this doesn't touch the game, write "Not affected".
-->

## Testing

<!--
What you played or loaded, and what happened. Attach a save as a ZIP file if it helps.
If you changed saves, load an older one and one from Windows.
You don't need to list the automated tests: they run on every pull request.
-->

## Checklist

- [ ] The pull request description links each issue this resolves
- [ ] Changes that players notice are in `CHANGELOG.md`
- [ ] No files from the original game are included
