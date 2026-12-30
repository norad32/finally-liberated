<!--
Choose the current release branch as the base. Only releases go into main.
For a release, leave the description blank. The workflow fills it in from the
changelog. Keep issue links outside the release notes. See docs/releasing.md.

Keep each pull request to one topic. Give it a title that says what changes,
such as "Stop Undo from stacking two units".
GitHub hides these comments, so you can leave them in.
-->

## Why

<!-- What problem does this solve? Link the relevant issues, for example #12. -->

## Changes

<!--
Start with what players will notice, then explain how it works.
Where should a reviewer start looking? What's still missing?
If the change is visible, include before and after screenshots.
-->

## Original game

<!--
What does the Windows game do in the same situation? Tell us how you checked,
for example by playing it, reading the manual or loading a save.
Explain any deliberate differences. If this doesn't affect the game, write "Not affected".
-->

## Testing

<!--
What did you play or load, and what happened? Attach a save as a ZIP file if it helps.
If you changed how saves work, try loading both an older save and one from the original game.
The automated tests run on every pull request, so you can skip listing them here.
-->

## Checklist

- [ ] I've linked each issue this resolves in the description.
- [ ] I've added any changes players will notice to `Unreleased` in `CHANGELOG.md`.
- [ ] I haven't included any files from the original game.
