# Releasing

Put the version and release title on one line in [version.txt](../version.txt):

```text
0.2.0 - Scouring
```

## Try the packages

Run [Linux release](../.github/workflows/release.yml) from **Actions**.

It checks each package's version. Download the Arch, Ubuntu and AppImage packages from the run's artifacts.

## Release notes

The [release script](../.github/scripts/release-notes.py) copies the notes
and issue links from `CHANGELOG.md` into the pull request and release.

What's in the full diff? Everything since the previous release, up to the latest commit on the pull request or the published tag.

For `release/v…` branches in this repository targeting `main`, the [workflow](../.github/workflows/release-pr.yml) previews `Unreleased` on drafts. When you open a pull request ready for review or mark a draft ready, it commits the dated section (UTC), an empty `Unreleased` section and updated comparison links. Edit the dated section from then on.

Each push refreshes the description. Keep `Fixes #12` and review notes outside the `release-notes` markers.

## Publish

1. Check `version.txt` and the `Unreleased` entries in the
   [changelog](../CHANGELOG.md). The branch name must match the version,
   for example `release/v0.2.0`.
2. Push the release branch and open a pull request to `main`:

    ```sh
    version=$(cut -d ' ' -f 1 version.txt)
    gh pr create --base main --head "release/v$version" --title "Release $version" --body ""
    ```

3. Review the notes and pull the workflow's changelog commit before making further edits. Once [Linux CI](../.github/workflows/ci.yml) passes, merge the pull request.
4. Tag the merged commit with the same number and a `v` prefix:

    ```sh
    git switch main
    git pull
    version=$(cut -d ' ' -f 1 version.txt)
    git tag "v$version"
    git push origin "v$version"
    ```

The tag must match `version.txt` and the changelog section can't be empty or missing. Once all three packages pass, the workflow publishes them with `SHA256SUMS` and the tagged release notes.
