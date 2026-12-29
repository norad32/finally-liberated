# Releasing

[version.txt](../version.txt) holds the version and release title on one line:

```text
0.2.0 - Scouring
```

## Try the packages

Run [Linux release](../.github/workflows/release.yml) manually from the
**Actions** tab. It builds the Arch, Ubuntu and AppImage packages, checks
the version each one reports and stores them as workflow artifacts.

## Release notes

Pull requests from `release/v…` in this repository to `main` and published
releases use the [same script](../.github/scripts/release-notes.py). It takes
the section of `CHANGELOG.md` for the version in `version.txt`, including the
issue links. The full diff compares the previous release with the pull
request's latest commit or the published tag.

The [pull request workflow](../.github/workflows/release-pr.yml) previews
`Unreleased` on a draft. When you open a pull request ready for review or
mark a draft ready, it commits `CHANGELOG.md` to the release branch. It
dates the version in UTC, leaves an empty `Unreleased` section above it
and updates the comparison links.

Each push refreshes the description. Once the version has its own section,
edit that section for any further changes to the release. The date stays
the same. Keep `Fixes #12` lines and other review notes outside the
`release-notes` markers. They stay in the pull request only.

## Publish

1. Check `version.txt` and the `Unreleased` entries in the
   [changelog](../CHANGELOG.md). The branch name must match the version,
   for example `release/v0.2.0`.
2. Push the release branch and open a pull request to `main`:

    ```sh
    version=$(cut -d ' ' -f 1 version.txt)
    gh pr create --base main --head "release/v$version" --title "Release $version" --body ""
    ```

3. Review the notes and the changelog commit. Pull the commit before making
   further edits. Wait for [Linux CI](../.github/workflows/ci.yml) to pass,
   then merge.
4. Tag the merged commit with the same number and a `v` prefix:

    ```sh
    git switch main
    git pull
    version=$(cut -d ' ' -f 1 version.txt)
    git tag "v$version"
    git push origin "v$version"
    ```

The workflow stops if the tag and `version.txt` differ or if the matching
changelog section is missing or empty. Once all three packages pass, it
publishes them with `SHA256SUMS` and the notes from the tagged changelog.
