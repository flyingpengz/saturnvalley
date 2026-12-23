#!/usr/bin/env bash
# Build the Mac apps, for Apple silicon and for Intel, on an Apple silicon Mac
# with nothing but Apple's command line tools.
#
#   bash tools/build_mac.sh [VERSION]
#
# Gets uv, CMake and Ninja into build/package/tools (no Homebrew, no administrator
# password), runs package_unix.sh and shows the finished ZIPs in Finder. Works
# from a downloaded copy of the source as well as from a git checkout. The Intel
# app needs Rosetta. MAC_ARCHS=arm64 leaves it out.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
version=${1:-$(sed -n 's/^#define SV_VERSION "\(.*\)"$/\1/p' "$root/port/unix/platform/sdl2_version.h")}
tools=$root/build/package/tools
log=$root/build/mac-build.log
out=$root/build/mac
read -ra archs <<<"${MAC_ARCHS:-arm64 x86_64}"

[ "$(uname -s)" = Darwin ] || { echo "This script is for macOS. See docs/building.md for other systems." >&2; exit 1; }
[ "$(uname -m)" = arm64 ] || { echo "This needs a Mac with Apple silicon, and a Terminal that does not use Rosetta." >&2; exit 1; }
case $root in
    *[[:space:]]*) echo "Move this folder somewhere without spaces in its path: $root" >&2; exit 1 ;;
esac
if ! xcode-select -p >/dev/null 2>&1; then
    xcode-select --install || true
    echo "Apple's command line tools are missing. Click Install in the window that opened,"
    echo "wait until it finishes, then run this command again."
    exit 1
fi

mkdir -p "$root/build" "$out"

# Build and run a tiny Intel program: that takes both an SDK with Intel support
# and Rosetta
intel_works() {
    echo 'int main(void) { return 0; }' >"$root/build/intel.c"
    clang -arch x86_64 -mmacosx-version-min=11.0 "$root/build/intel.c" -o "$root/build/intel" || return 1
    "$root/build/intel" 2>/dev/null
}
if [[ " ${archs[*]} " == *" x86_64 "* ]] && ! intel_works; then
    echo "The Intel app needs Rosetta, Apple's add-on for Intel apps."
    softwareupdate --install-rosetta || true
    intel_works || {
        echo "Intel programs still don't run on this Mac. To build only the Apple silicon app:" >&2
        echo "    MAC_ARCHS=arm64 bash $0" >&2
        exit 1
    }
fi

# A zip has no time zone, so its files can come out dated in the future, and Ninja
# then never finishes checking them
touch "$root/build/now"
find "$root" ! -type l -newer "$root/build/now" -exec touch {} +
trap 'echo; echo "The build stopped. Everything it printed is in $log" >&2' ERR
{
    sw_vers
    clang --version
    if [ ! -x "$tools/bin/uv" ] || [ ! -x "$tools/bin/cmake" ] || [ ! -x "$tools/bin/ninja" ]; then
        rm -rf "$tools"
        /usr/bin/python3 -m venv "$tools"
        "$tools/bin/python3" -m pip install -q --upgrade pip
        "$tools/bin/python3" -m pip install -q uv cmake ninja
    fi
    for arch in "${archs[@]}"; do
        echo "=== $arch"
        PATH=$tools/bin:$PATH MAC_ARCH=$arch bash "$root/tools/package_unix.sh" "$version" "$out"
        work=$root/build/package
        [ "$arch" = arm64 ] || work+=-$arch
        # A first start without a window, to catch a missing library or a bad signature
        "$work/SaturnValley/SaturnValley.app/Contents/MacOS/SaturnValley" --profile-info
    done
} 2>&1 | tee "$log"

echo
echo "Done. The finished ZIPs are in the Finder window that just opened."
open "$out"
