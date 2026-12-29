#!/usr/bin/env bash
set -euo pipefail

root=$PWD
version=$(cut -d ' ' -f 1 version.txt)
work=$root/build/appimage
app=$work/AppDir
deps=$work/deps
mkdir -p "$work" build/dist
cd "$work"

fetch() {
    local file=${1##*/}
    if [[ ! -f $file ]]; then
        curl -fsSL --retry 3 "$1" -o "$file"
    fi
    echo "$2  $file" | sha256sum --check
}

fetch https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz \
    60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
fetch https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz \
    8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac
fetch https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
    ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
fetch https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

# SDL loads host video and audio drivers dynamically.
tar -xf SDL3-3.4.22.tar.gz
cmake -S SDL3-3.4.22 -B sdl -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$deps" -DCMAKE_INSTALL_LIBDIR=lib \
    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF
cmake --build sdl
cmake --install sdl

# The player supplies its own IO and only decodes Smacker video and audio.
tar -xf ffmpeg-8.1.4.tar.xz
(
    cd ffmpeg-8.1.4
    ./configure --prefix=/usr --disable-autodetect --disable-x86asm \
        --disable-programs --disable-doc --disable-network --disable-everything \
        --disable-avdevice --disable-avfilter --disable-swresample --disable-swscale \
        --enable-shared --disable-static --enable-demuxer=smacker --enable-decoder=smacker,smackaud
    make -j"${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
    make install DESTDIR=../ffmpeg
)

cd "$root"
PKG_CONFIG_LIBDIR="$work/ffmpeg/usr/lib/pkgconfig" PKG_CONFIG_SYSROOT_DIR="$work/ffmpeg" \
    cmake --preset release -B "$work/game" -DCMAKE_PREFIX_PATH="$deps" \
        -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc"
cmake --build "$work/game"
rm -rf "$app"
cmake --install "$work/game" --prefix "$app/usr" --strip
mkdir -p "$app/usr/lib" "$app/usr/share/doc/finally-liberated"
cp -a "$deps"/lib/libSDL3.so.* "$work"/ffmpeg/usr/lib/libav*.so.* "$app/usr/lib/"
cp LICENSE NOTICE "$work/SDL3-3.4.22/LICENSE.txt" "$work/ffmpeg-8.1.4/COPYING.LGPLv2.1" \
    "$work/ffmpeg-8.1.4.tar.xz" packaging/appimage.sh "$app/usr/share/doc/finally-liberated/"
cp "$app/usr/share/applications/finally-liberated.desktop" \
    "$app/usr/share/icons/hicolor/1024x1024/apps/finally-liberated.png" "$app/"
install -m755 packaging/AppRun "$app/AppRun"
desktop-file-validate "$app/finally-liberated.desktop"

image=$root/build/dist/finally-liberated-$version-x86_64.AppImage
cd "$work"
chmod +x appimagetool-x86_64.AppImage
ARCH=x86_64 ./appimagetool-x86_64.AppImage --appimage-extract-and-run \
    --runtime-file runtime-x86_64 "$app" "$image"
test "$("$image" --appimage-extract-and-run --version)" = "Finally Liberated $version"
