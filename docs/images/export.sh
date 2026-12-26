#!/bin/sh
# Exports UMLet diagrams as PNG files with a transparent background.
# UMLET_HOME is the folder with umlet.jar. Needs Java and rsvg-convert.
# Usage: UMLET_HOME=~/umlet docs/images/export.sh [FILE.uxf...]
set -eu

: "${UMLET_HOME:?set it to the folder with umlet.jar}"

if [ $# -eq 0 ]; then
    set -- "$(dirname "$0")"/*.uxf
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

for source in "$@"; do
    name=$(basename "$source" .uxf)
    cp "$source" "$work/$name.uxf"
    java -Djava.awt.headless=true -jar "$UMLET_HOME/umlet.jar" -action=convert -format=svg \
        -filename="$work/$name.uxf" >/dev/null 2>&1
    rsvg-convert --zoom 2 "$work/$name.svg" --output "${source%.uxf}.png"
    echo "${source%.uxf}.png"
done
