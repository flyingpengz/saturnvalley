#!/usr/bin/env bash
# Build SaturnValley and package it for Linux (AppImage) or macOS (zipped app).
#
#   tools/package_unix.sh VERSION [OUT_DIR]
#
# Builds everything from pinned sources in build/package: libusb and SDL3 (with
# the Switch 2 controller driver, as on Windows), sdl2-compat, the game and the
# setup tool. Nothing here needs a ROM. Run it on the oldest system to support:
# an AppImage needs at least the glibc it was built with (see docs/building.md).
set -euo pipefail

version=${1:?usage: tools/package_unix.sh VERSION [OUT_DIR]}
root=$(cd "$(dirname "$0")/.." && pwd)
# The game compares its version with the latest release, so the two must agree
source_version=$(sed -n 's/^#define SV_VERSION "\(.*\)"$/\1/p' "$root/port/unix/platform/sdl2_version.h")
[ "$version" = "$source_version" ] || {
    echo "This source is version $source_version. Set SV_VERSION in sdl2_version.h to package $version." >&2
    exit 1
}
system=$(uname -s)
machine=$(uname -m)
# MAC_ARCH=x86_64 builds for Intel on an Apple silicon Mac. The setup tool then
# needs Rosetta, because PyInstaller only packs the Python it runs in.
arch=${MAC_ARCH:-$machine}
work=$root/build/package
[ "$arch" = "$machine" ] || work+=-$arch
out=${2:-$work}
prefix=$work/deps
game=$work/game
package=$root/port/unix/package
export MACOSX_DEPLOYMENT_TARGET=11.0

SDL3_VERSION=3.4.22
SDL2_COMPAT_VERSION=2.32.76
LIBUSB_VERSION=1.0.29
LIBUSB_SHA256=5977fc950f8d1395ccea9bd48c06b3f808fd3c2c961b44b0c2e6e29fc3a70a85
REDUX_COMMIT=ee106660fd44e0212642a49b3b4c9860fbc59fe1
RUNTIME_VERSION=20251108
LIBFUSE_VERSION=3.15.0
LIBFUSE_SHA256=70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0
SQUASHFUSE_VERSION=0.5.2
SQUASHFUSE_SHA256=db0238c5981dabbd80ee09ae15387f390091668ca060a7bc38047912491443d3

mac_arch= # CMake only takes this on a Mac
[ "$system" != Darwin ] || mac_arch=$arch

mkdir -p "$work" "$out"
out=$(cd "$out" && pwd)

fetch() { # URL FILE SHA256
    [ -f "$2" ] || curl -fsSL -o "$2" "$1"
    echo "$3  $2" | shasum -a 256 -c - >/dev/null || { echo "Checksum mismatch: $2" >&2; exit 1; }
}

clone() { # REPO TAG
    [ -d "$work/$1" ] || git clone -q -c advice.detachedHead=false --depth 1 --branch "release-$2" \
        "https://github.com/libsdl-org/$1.git" "$work/$1"
}

build_deps() {
    [ -f "$prefix/.done" ] && return
    fetch "https://github.com/libusb/libusb/releases/download/v$LIBUSB_VERSION/libusb-$LIBUSB_VERSION.tar.bz2" \
        "$work/libusb.tar.bz2" "$LIBUSB_SHA256"
    tar -xjf "$work/libusb.tar.bz2" -C "$work"
    clone SDL "$SDL3_VERSION"
    clone sdl2-compat "$SDL2_COMPAT_VERSION"
    # On Linux SDL opens libusb when it needs it. On macOS it is linked in, so
    # the app has no library to look for.
    local usb=(--disable-static) sdl=(-DSDL_HIDAPI_LIBUSB_SHARED=ON)
    if [ "$system" = Darwin ]; then
        # pipe2 is new in macOS 27, and calling it crashes on older versions
        usb=(--disable-shared ac_cv_func_pipe2=no --host="${arch/arm64/aarch64}-apple-darwin" CC="clang -arch $arch")
        sdl=(-DSDL_HIDAPI_LIBUSB_SHARED=OFF -DCMAKE_SHARED_LINKER_FLAGS="-framework Security -framework IOKit -framework CoreFoundation")
    fi
    # Without its default -g, which leaves the builder's folder names in the Mac app
    (cd "$work/libusb-$LIBUSB_VERSION" && ./configure -q --prefix="$prefix" CFLAGS=-O2 "${usb[@]}" && make -s -j4 install)
    export PKG_CONFIG_PATH=$prefix/lib/pkgconfig
    # shellcheck disable=SC2016 # $ORIGIN is for the dynamic linker
    local common=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib
        -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_INSTALL_RPATH='$ORIGIN'
        -DCMAKE_OSX_ARCHITECTURES="$mac_arch"
        # SDL's error messages name its source files: leave out the builder's folders
        -DCMAKE_C_FLAGS="-ffile-prefix-map=$work/=" -DCMAKE_OBJC_FLAGS="-ffile-prefix-map=$work/=")
    cmake -S "$work/SDL" -B "$work/SDL/build" "${common[@]}" -DSDL_HIDAPI_LIBUSB=ON "${sdl[@]}" \
        -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
    cmake --build "$work/SDL/build" --target install
    cmake -S "$work/sdl2-compat" -B "$work/sdl2-compat/build" "${common[@]}" -DSDL2COMPAT_TESTS=OFF
    cmake --build "$work/sdl2-compat/build" --target install
    local lib
    lib=$(ls "$prefix"/lib/libSDL3.so.0 "$prefix"/lib/libSDL3.0.dylib 2>/dev/null || true)
    grep -aq HIDAPI_DriverSwitch2 "$lib" || { echo "SDL3 has no Switch 2 driver: is libusb missing?" >&2; exit 1; }
    touch "$prefix/.done"
}

build_game() {
    # shellcheck disable=SC2016
    local rpath='$ORIGIN/../lib' link="-static-libstdc++ -static-libgcc"
    if [ "$system" = Darwin ]; then
        rpath=@executable_path/../Frameworks
        link=
    fi
    cmake -S "$root/port/unix" -B "$game" -G Ninja -DCMAKE_BUILD_TYPE=Release -DEB_RUNTIME_ASSETS=ON -DEB_WERROR=OFF \
        -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON -DCMAKE_INSTALL_RPATH="$rpath" \
        -DCMAKE_EXE_LINKER_FLAGS="$link" -DCMAKE_OSX_ARCHITECTURES="$mac_arch"
    cmake --build "$game"
}

build_setup_tool() {
    fetch "https://raw.githubusercontent.com/ShadowOne333/MaternalBound-Redux/$REDUX_COMMIT/Patches/MaternalBound-Redux.bps" \
        "$work/MaternalBound-Redux.bps" f36806e3f7c675b71321bbd102aa888df7b867380e78f67038a91d697a35eca1
    export UV_PROJECT_ENVIRONMENT=$work/venv
    cd "$root"
    local python=3.12
    [ "$arch" = "$machine" ] || python=cpython-3.12-macos-$arch-none
    "$work/venv/bin/python" --version >/dev/null 2>&1 ||
        uv venv -q --clear --managed-python --python "$python" "$work/venv"
    # ebtools takes its version from git, which a downloaded copy of the source lacks
    [ -e "$root/.git" ] || export SETUPTOOLS_SCM_PRETEND_VERSION=$version
    VIRTUAL_ENV=$work/venv uv pip install -q . pyinstaller
    local env=()
    if [ "$system" = Darwin ]; then
        # Give PyInstaller Apple's real tools. The ones in /usr/bin only find them
        # through a library that Intel programs, such as its Python here, can't load.
        env=(PATH="$(dirname "$(xcrun -f install_name_tool)"):$PATH" CODESIGN_ALLOCATE="$(xcrun -f codesign_allocate)")
    fi
    env ${env[@]+"${env[@]}"} "$work/venv/bin/python" tools/setup_tool/build.py --dest "$game" \
        --redux-bps "$work/MaternalBound-Redux.bps" --no-preview
    # It exits with its usage when given no files
    local usage
    usage=$("$game/saturnvalley-setup" 2>&1 || true)
    case $usage in
        *"Redux patch: bundled"*) ;;
        *) echo "The setup tool does not run: $usage" >&2; exit 1 ;;
    esac
}

copy_licenses() { # DIR
    mkdir -p "$1"
    cp "$root/LICENSE" "$1/GPL-3.0.txt"
    cp "$root/third_party/MaternalBound-Redux/LICENSE" "$1/MaternalBound-Redux.txt"
    cp "$root/third_party/MaternalBound-Redux/README.md" "$1/MaternalBound-Redux-credits.md"
    cp "$root/third_party/eb-randomizer/LICENSE" "$1/eb-randomizer.txt"
    cp "$root/third_party/eb-randomizer/README.md" "$1/eb-randomizer-credits.md"
    cp "$root/src/vendor/tamp/LICENSE" "$1/tamp.txt"
    cp "$root/port/unix/vendor/imgui/LICENSE.txt" "$1/ImGui.txt"
    cp "$root/port/unix/vendor/rcheevos/LICENSE" "$1/rcheevos.txt"
    cp "$root/src/vendor/lakesnes/LICENSE.txt" "$1/LakeSnes.txt"
    cp "$work/SDL/LICENSE.txt" "$1/SDL3.txt"
    cp "$work/sdl2-compat/LICENSE.txt" "$1/sdl2-compat.txt"
    cp "$work/libusb-$LIBUSB_VERSION/COPYING" "$1/libusb.txt"
}

# The program at the front of an AppImage, which mounts the rest of the file. The
# published one gives up on systems without FUSE. runtime.patch makes it unpack
# itself to a temporary folder there. Built as upstream's scripts/ do.
build_runtime() {
    local src=$work/type2-runtime static=$work/runtime-deps
    [ -f "$work/runtime" ] && [ "$work/runtime" -nt "$package/runtime.patch" ] && return
    rm -rf "$src" "$static"
    git clone -q -c advice.detachedHead=false --depth 1 --branch "$RUNTIME_VERSION" \
        https://github.com/AppImage/type2-runtime.git "$src"
    git -C "$src" apply "$package/runtime.patch"
    fetch "https://github.com/libfuse/libfuse/releases/download/fuse-$LIBFUSE_VERSION/fuse-$LIBFUSE_VERSION.tar.xz" \
        "$work/fuse.tar.xz" "$LIBFUSE_SHA256"
    fetch "https://github.com/vasi/squashfuse/archive/$SQUASHFUSE_VERSION.tar.gz" \
        "$work/squashfuse.tar.gz" "$SQUASHFUSE_SHA256"
    rm -rf "$work/fuse-$LIBFUSE_VERSION" "$work/squashfuse-$SQUASHFUSE_VERSION"
    tar -xf "$work/fuse.tar.xz" -C "$work"
    tar -xf "$work/squashfuse.tar.gz" -C "$work"
    (
        cd "$work/fuse-$LIBFUSE_VERSION"
        patch -p1 <"$src/patches/libfuse/mount.c.diff"
        meson setup build --prefix="$static" --libdir=lib --buildtype=release --default-library=static \
            -Dutils=false -Dexamples=false -Dtests=false
        ninja -C build install
    )
    export PKG_CONFIG_PATH=$static/lib/pkgconfig
    (
        cd "$work/squashfuse-$SQUASHFUSE_VERSION"
        ./autogen.sh
        CFLAGS="-Os -ffunction-sections -fdata-sections" ./configure --prefix="$static" --disable-shared \
            --disable-demo --without-xz --without-lzo --without-lz4
        make -j4 install
        mkdir -p "$static/include/squashfuse"
        cp ./*.h "$static/include/squashfuse/"
    )
    (
        cd "$src/src/runtime"
        clang -std=gnu99 -Os -D_FILE_OFFSET_BITS=64 "-DGIT_COMMIT=\"$RUNTIME_VERSION-saturnvalley\"" \
            -T data_sections.ld -ffunction-sections -fdata-sections -Wl,--gc-sections -static -Wall \
            -I"$static/include" -I"$static/include/squashfuse" -I"$static/include/fuse3" runtime.c -L"$static/lib" \
            -lsquashfuse -lsquashfuse_ll -lzstd -lz -lfuse3 -lpthread -ldl -o "$work/runtime.new"
    )
    strip "$work/runtime.new"
    # AppImage's own marker, which has to go in after strip
    printf 'AI\002' | dd of="$work/runtime.new" bs=1 count=3 seek=8 conv=notrunc status=none
    mv "$work/runtime.new" "$work/runtime"
}

package_linux() {
    local app=$work/AppDir
    [ "$arch" = x86_64 ] || { echo "Only x86_64 AppImages are set up" >&2; exit 1; }
    rm -rf "$app"
    mkdir -p "$app/usr/bin" "$app/usr/lib"
    cp "$game/earthbound" "$app/usr/bin/saturnvalley"
    cp "$game/saturnvalley-setup" "$game/characters.zip" "$app/usr/bin/"
    strip "$app/usr/bin/saturnvalley"
    cp -L "$prefix"/lib/{libSDL2-2.0.so.0,libSDL3.so.0,libusb-1.0.so.0} "$app/usr/lib/"
    strip "$app"/usr/lib/*
    copy_licenses "$app/usr/share/licenses/saturnvalley"
    cp "$work/type2-runtime/LICENSE" "$app/usr/share/licenses/saturnvalley/AppImage-runtime.txt"
    cp "$work/fuse-$LIBFUSE_VERSION/LGPL2.txt" "$app/usr/share/licenses/saturnvalley/libfuse.txt"
    cp "$work/squashfuse-$SQUASHFUSE_VERSION/LICENSE" "$app/usr/share/licenses/saturnvalley/squashfuse.txt"
    cp "$package/saturnvalley.desktop" "$root/recomplauncher.json" "$app/"
    "$work/venv/bin/python" "$package/make_icon.py" "$app/saturnvalley.png"
    ln -s saturnvalley.png "$app/.DirIcon"
    ln -s usr/bin/saturnvalley "$app/AppRun"

    local image=$out/SaturnValley-Linux-x86_64.AppImage
    rm -f "$work/app.squashfs"
    mksquashfs "$app" "$work/app.squashfs" -root-owned -noappend -comp zstd -quiet -no-progress
    cat "$work/runtime" "$work/app.squashfs" >"$image"
    chmod +x "$image"
    echo "Wrote $image"
}

package_macos() {
    # Put together outside the source folder: iCloud keeps adding attributes to
    # files on the Desktop or in Documents, and codesign refuses those
    local stage folder app name=AppleSilicon-arm64 kind="Mac with Apple silicon"
    [ "$arch" = arm64 ] || { name=Intel-x64; kind="Mac with an Intel processor"; }
    stage=$(mktemp -d)
    folder=$stage/SaturnValley
    app=$folder/SaturnValley.app
    mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks" "$app/Contents/Resources"
    cp "$game/earthbound" "$app/Contents/MacOS/SaturnValley"
    # SDL_GetBasePath() is the Resources folder in an app
    cp "$game/saturnvalley-setup" "$game/characters.zip" "$app/Contents/Resources/"
    cp -L "$prefix/lib/libSDL2-2.0.0.dylib" "$app/Contents/Frameworks/"
    cp -L "$prefix/lib/libSDL3.0.dylib" "$app/Contents/Frameworks/libSDL3.dylib"
    copy_licenses "$app/Contents/Resources/licenses"
    sed -e "s/@VERSION@/$version/" -e "s/@MACOS@/$MACOSX_DEPLOYMENT_TARGET/" "$package/Info.plist" >"$app/Contents/Info.plist"
    "$work/venv/bin/python" "$package/make_icon.py" "$app/Contents/Resources/SaturnValley.icns"
    sed "s/@KIND@/$kind/" "$package/start-here-mac.txt" >"$folder/START HERE.txt"
    cp "$root/recomplauncher.json" "$folder/"
    # Not xattr -r, which macOS 27 no longer has
    find "$app" -exec xattr -c {} +
    # Apple silicon only runs signed code. "-" is a signature without an identity.
    codesign --force --sign - "$app"/Contents/Frameworks/*.dylib
    codesign --force --sign - "$app"
    codesign --verify --deep --strict "$app"
    local zip=$out/SaturnValley-Mac-$name.zip
    rm -f "$zip"
    ditto -c -k --keepParent "$folder" "$zip"
    rm -rf "$work/SaturnValley"
    ditto "$folder" "$work/SaturnValley"
    rm -rf "$stage"
    echo "Wrote $zip"
}

build_deps
build_game
build_setup_tool
if [ "$system" = Darwin ]; then package_macos; else build_runtime; package_linux; fi
