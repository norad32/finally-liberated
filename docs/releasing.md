# Releasing

[version.txt](../version.txt) holds the version and release title on one line:

```text
0.1.0 - Liberated
```

## Try the packages

Run [Linux release](../.github/workflows/release.yml) manually from the
**Actions** tab. It builds the Arch, Ubuntu and AppImage packages, checks
the version each one reports and stores them as workflow artifacts.

## Publish

1. Update `version.txt`. In the [changelog](../CHANGELOG.md), rename
   `Unreleased` to the new version and date, add an empty `Unreleased`
   section above it and update the links at the bottom. Commit both files.
2. Push the release branch and open a pull request to `main`. Its description is
   the new changelog section, so it lists everything that `main` doesn't have yet:

    ```sh
    version=$(cut -d ' ' -f 1 version.txt)
    sed -n "/^## \[$version\]/,/^## \[/{/^## \[/!p}" CHANGELOG.md |
        gh pr create --base main --title "Release $version" --body-file -
    ```

    If the changelog changes later, run the `sed` command again and pass it to
    `gh pr edit --body-file -`.
3. Wait for [Linux CI](../.github/workflows/ci.yml) to pass, then merge.
4. Tag the merged commit with the same number and a `v` prefix:

    ```sh
    git switch main
    git pull
    git tag v0.1.0
    git push origin v0.1.0
    ```

The workflow stops if the tag and `version.txt` differ. Once all three
packages pass, it creates a GitHub release containing them, `SHA256SUMS`
and generated release notes.
