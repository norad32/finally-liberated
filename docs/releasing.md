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
2. Wait for [Linux CI](../.github/workflows/ci.yml) to pass.
3. Push a tag with the same number and a `v` prefix:

    ```sh
    git tag v0.1.0
    git push origin v0.1.0
    ```

The workflow stops if the tag and `version.txt` differ. Once all three
packages pass, it creates a GitHub release containing them, `SHA256SUMS`
and generated release notes.
