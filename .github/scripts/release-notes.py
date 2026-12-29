import argparse
import re
import sys
from datetime import datetime, timezone
from pathlib import Path

COMPARE = "https://github.com/norad32/finally-liberated/compare"
CHANGELOG = Path("CHANGELOG.md")


def prepare_release(changelog, version, previous):
    if tuple(map(int, version.split("."))) <= tuple(map(int, previous.split("."))):
        sys.exit(f"Expected a version newer than {previous}")
    date = datetime.now(timezone.utc).date()
    heading = f"## [Unreleased]\n\n## [{version}] - {date}"
    changelog = re.sub(r"^## \[Unreleased\].*$", heading, changelog, count=1, flags=re.M)
    links = f"[unreleased]: {COMPARE}/v{version}...HEAD\n[{version}]: {COMPARE}/v{previous}...v{version}"
    changelog, count = re.subn(r"^\[unreleased\]: .*$", links, changelog, flags=re.M | re.I)
    if count != 1:
        sys.exit("Expected one Unreleased comparison link")
    CHANGELOG.write_text(changelog, encoding="utf-8")


def release_notes(version, pr_commit, prepare):
    changelog = CHANGELOG.read_text(encoding="utf-8")
    text = re.split(r"^\[unreleased\]:", changelog, maxsplit=1, flags=re.M | re.I)[0]
    headings = list(re.finditer(r"^## \[(Unreleased|\d+\.\d+\.\d+)\].*$", text, re.M))
    versions = [heading[1] for heading in headings]
    if versions[:1] != ["Unreleased"] or len(set(versions)) != len(versions):
        sys.exit("Expected Unreleased followed by distinct release versions")

    pending = version not in versions
    if pending and not (pr_commit or prepare):
        sys.exit(f"Missing changelog section for {version}")
    if not pending and versions[1] != version:
        sys.exit(f"{version} is not the latest release in the changelog")

    index = 0 if pending else 1
    start = headings[index].end()
    end = headings[index + 1].start() if index + 1 < len(headings) else len(text)
    changes = text[start:end].strip()
    if not changes:
        sys.exit(f"No changelog entries for {versions[index]}")

    notes = "Linux x86-64: Arch Linux, Ubuntu 26.04 and AppImage. Original game data required."
    notes += f"\n\n{changes}"
    if index + 1 < len(versions):
        previous = versions[index + 1]
        if pending and prepare:
            prepare_release(changelog, version, previous)
        target = pr_commit or f"v{version}"
        notes += f"\n\n[Full diff since v{previous}]({COMPARE}/v{previous}...{target})"
    elif pending:
        sys.exit("Missing previous release in the changelog")
    return notes


def update_description(body, notes):
    start = "<!-- release-notes:start -->"
    end = "<!-- release-notes:end -->"
    block = f"{start}\n{notes}\n{end}"
    if start in body or end in body:
        before, _, rest = body.partition(start)
        _, marker, after = rest.partition(end)
        if not marker or body.count(start) != 1 or body.count(end) != 1:
            sys.exit("Check the release note markers in the pull request description")
        return before + block + after

    template = Path(".github/pull_request_template.md").read_text(encoding="utf-8")
    if not body.strip() or body.strip() == template.strip():
        return block
    return f"{body.rstrip()}\n\n{block}"


parser = argparse.ArgumentParser()
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--pr-commit", help="Update the pull request description from stdin for this commit")
mode.add_argument("--prepare", action="store_true", help="Date the release in CHANGELOG.md and update its links")
args = parser.parse_args()
version = Path("version.txt").read_text(encoding="utf-8").partition(" ")[0]
if not re.fullmatch(r"\d+\.\d+\.\d+", version):
    sys.exit("Invalid version in version.txt")
notes = release_notes(version, args.pr_commit, args.prepare)
if args.pr_commit:
    notes = update_description(sys.stdin.read().rstrip("\n"), notes)
print(notes)
