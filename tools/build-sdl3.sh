#!/usr/bin/env bash
# Build SDL3 with libusb so SDL's Switch 2 controller driver is included.
# MSYS2's own SDL3 package leaves libusb out, so a Switch 2 Pro Controller
# shows up as a joystick with no button map. Run from a UCRT64 login shell:
#
#   pacman -S --needed mingw-w64-ucrt-x86_64-libusb
#   tools/build-sdl3.sh [DIR]
#
# Then copy DIR/SDL/build/SDL3.dll and /ucrt64/bin/libusb-1.0.dll next to
# earthbound.exe, or pass --sdl3 DIR/SDL/build/SDL3.dll to package_windows.py.
# Keep the version in step with MSYS2's sdl2-compat.
set -euo pipefail
version=release-3.4.22
dir=${1:-deps}
mkdir -p "$dir"
if [ ! -d "$dir/SDL" ]; then
    git clone --depth 1 --branch "$version" https://github.com/libsdl-org/SDL.git "$dir/SDL"
fi
cmake -S "$dir/SDL" -B "$dir/SDL/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DSDL_HIDAPI_LIBUSB=ON -DSDL_HIDAPI_LIBUSB_SHARED=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
cmake --build "$dir/SDL/build"
grep -aq HIDAPI_DriverSwitch2 "$dir/SDL/build/SDL3.dll" || {
    echo "SDL3.dll has no Switch 2 driver: is libusb installed?" >&2
    exit 1
}
echo "Built $dir/SDL/build/SDL3.dll with the Switch 2 driver"
