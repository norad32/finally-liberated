#!/usr/bin/env bash
set -euo pipefail

version=$(cut -d ' ' -f 1 version.txt)
cmake --preset release
cmake --build --preset release
mkdir -p build/dist build/deb
stage=$(mktemp -d build/deb/stage.XXXXXX)
trap 'rm -rf "$stage"' EXIT
cmake --install build/release --prefix "$PWD/$stage/usr" --strip
install -Dm644 LICENSE "$stage/usr/share/doc/finally-liberated/copyright"
install -Dm644 NOTICE "$stage/usr/share/doc/finally-liberated/NOTICE"

# Let Ubuntu resolve the SDL, FFmpeg and compiler runtime package names and versions.
mkdir -p build/deb/debian "$stage/DEBIAN"
echo 'Source: finally-liberated' > build/deb/debian/control
deps=$(cd build/deb && dpkg-shlibdeps -O -e"../../$stage/usr/bin/finally-liberated")
[[ $deps == shlibs:Depends=?* ]]
cat > "$stage/DEBIAN/control" <<EOF
Package: finally-liberated
Version: $version-1
Architecture: amd64
Section: games
Priority: optional
Maintainer: norad32 <norad32@users.noreply.github.com>
Homepage: https://github.com/norad32/finally-liberated
Depends: ${deps#shlibs:Depends=}
Description: Turn-based strategy game
 Requires the original game data.
EOF
package=build/dist/finally-liberated_${version}-1_amd64.deb
chmod 755 "$stage"
dpkg-deb --root-owner-group --build "$stage" "$package"
dpkg-deb --info "$package"
dpkg-deb --extract "$package" "$stage/check"
test "$("$stage/check/usr/bin/finally-liberated" --version)" = "Finally Liberated $version"
