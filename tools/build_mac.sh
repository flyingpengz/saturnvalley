#!/usr/bin/env bash
# Build the Mac app on a Mac with nothing but Apple's command line tools.
#
#   bash tools/build_mac.sh [VERSION]
#
# Gets uv, CMake and Ninja into build/package/tools (no Homebrew, no administrator
# password), runs package_unix.sh and shows the finished app in Finder. Works
# from a downloaded copy of the source as well as from a git checkout.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
tools=$root/build/package/tools
log=$root/build/mac-build.log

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

mkdir -p "$root/build"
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
    PATH=$tools/bin:$PATH bash "$root/tools/package_unix.sh" "${1:-0.6.0}"
    # A first start without a window, to catch a missing library or a bad signature
    "$root/build/package/SaturnValley/SaturnValley.app/Contents/MacOS/SaturnValley" --profile-info
} 2>&1 | tee "$log"

echo
echo "Done. Your app is in the Finder window that just opened."
open "$root/build/package/SaturnValley"
