#!/usr/bin/env bash
set -euo pipefail

version=$(cut -d ' ' -f 1 version.txt)
export BUILDDIR=$PWD/build/arch PKGDEST=$PWD/build/dist
mkdir -p "$BUILDDIR" "$PKGDEST"
(
    cd packaging
    makepkg --cleanbuild --force --noconfirm
)
package=$PKGDEST/finally-liberated-$version-1-x86_64.pkg.tar.zst
pacman -Qip "$package"
check=$(mktemp -d "$BUILDDIR/check.XXXXXX")
trap 'rm -rf "$check"' EXIT
bsdtar -xf "$package" -C "$check"
test "$("$check/usr/bin/finally-liberated" --version)" = "Finally Liberated $version"
