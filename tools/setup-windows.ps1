<#
.SYNOPSIS
    Set up a Windows PC to build and play SaturnValley.

.DESCRIPTION
    Installs Git, MSYS2 (UCRT64 GCC, CMake, Ninja, pkgconf, SDL2) and uv with winget,
    clones the repository (or updates an existing clone), builds earthbound.exe and the
    first-launch setup tool, and copies the runtime DLLs next to the game.
    Safe to run again: installed tools are skipped and an existing clone is pulled.

    The ROM is never downloaded or copied by this script. Put your own EarthBound (USA)
    ROM next to earthbound.exe afterwards; the first launch builds the game data from it.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File setup-windows.ps1
    powershell -ExecutionPolicy Bypass -File setup-windows.ps1 -Dir D:\SaturnValley -Branch main
#>
param(
    [string]$Dir = "$HOME\SaturnValley",
    [string]$Branch = "main",
    [string]$Repo = "https://github.com/flyingpengz/saturnvalley.git",
    [int]$Width = 400,
    [int]$Height = 224,
    [switch]$UpdateMsys2   # also run a full MSYS2 upgrade (pacman -Syu) on an existing install
)

$ErrorActionPreference = "Stop"
$Msys = "C:\msys64"

function Step($msg) { Write-Host "`n==> $msg" -ForegroundColor Cyan }

function Refresh-Path {
    $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" +
                [Environment]::GetEnvironmentVariable("Path", "User")
}

function Ensure-Winget($id, $check) {
    if (& $check) { Write-Host "  $id already installed"; return }
    Write-Host "  installing $id"
    winget install --id $id -e --silent --accept-package-agreements --accept-source-agreements
    if ($LASTEXITCODE -ne 0 -and -not (& $check)) { throw "winget install $id failed" }
    Refresh-Path
}

function Msys($cmd) {
    $env:MSYSTEM = "UCRT64"
    $env:CHERE_INVOKING = "1"
    & "$Msys\usr\bin\bash.exe" -lc $cmd
    if ($LASTEXITCODE -ne 0) { throw "MSYS2 command failed: $cmd" }
}

if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
    throw "winget is missing. Install 'App Installer' from the Microsoft Store, then run this again."
}

Step "Installing tools (Git, MSYS2, uv)"
$freshMsys = -not (Test-Path "$Msys\usr\bin\bash.exe")
Ensure-Winget "Git.Git" { [bool](Get-Command git -ErrorAction SilentlyContinue) }
Ensure-Winget "MSYS2.MSYS2" { Test-Path "$Msys\usr\bin\bash.exe" }
Ensure-Winget "astral-sh.uv" { [bool](Get-Command uv -ErrorAction SilentlyContinue) }

# A full system upgrade only on a fresh MSYS2 (its first update needs two passes)
# or when asked: an existing, working toolchain is not upgraded behind your back.
if ($freshMsys -or $UpdateMsys2) {
    Step "Updating MSYS2 itself"
    & "$Msys\usr\bin\bash.exe" -lc "pacman -Syu --noconfirm" | Out-Host
    & "$Msys\usr\bin\bash.exe" -lc "pacman -Syu --noconfirm" | Out-Host
}

Step "Installing MSYS2 packages"
Msys "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-SDL2"

Step "Getting the code into $Dir\saturnvalley"
New-Item -ItemType Directory -Force -Path $Dir | Out-Null
$src = Join-Path $Dir "saturnvalley"
if (Test-Path (Join-Path $src ".git")) {
    git -C $src fetch origin
    git -C $src checkout $Branch
    git -C $src pull --ff-only
} else {
    git clone $Repo $src
    git -C $src checkout $Branch
}
git -C $src submodule update --init
if ($LASTEXITCODE -ne 0) { throw "git failed" }

Step "Python tools (uv venv + ebtools + PyInstaller)"
Push-Location $src
try {
    uv venv --allow-existing
    uv pip install -e . pyinstaller
    if ($LASTEXITCODE -ne 0) { throw "uv pip install failed" }

    Step "Building earthbound.exe (${Width}x${Height})"
    $unixSrc = (& "$Msys\usr\bin\cygpath.exe" -u $src).Trim()
    Msys "cd '$unixSrc/port/unix' && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DEB_VIEWPORT_WIDTH=$Width -DEB_VIEWPORT_HEIGHT=$Height && cmake --build build"

    Step "Building saturnvalley-setup.exe"
    uv run --no-sync python tools/setup_tool/build.py --dest port/unix/build
    if ($LASTEXITCODE -ne 0) { throw "setup tool build failed" }
} finally {
    Pop-Location
}

Step "Copying runtime DLLs next to the game"
$build = Join-Path $src "port\unix\build"
foreach ($dll in "SDL2.dll", "SDL3.dll", "libiconv-2.dll", "libwinpthread-1.dll", "libgcc_s_seh-1.dll") {
    $from = Join-Path "$Msys\ucrt64\bin" $dll
    if (Test-Path $from) { Copy-Item $from $build -Force }
}

$exe = Join-Path $build "earthbound.exe"
if (-not (Test-Path $exe)) { throw "Build finished but $exe is missing" }

Write-Host "`nDone." -ForegroundColor Green
Write-Host "Game: $exe"
Write-Host "Next: copy your own EarthBound (USA) ROM (.sfc/.smc) into $build and launch earthbound.exe."
Write-Host "First launch builds the game data from it (about a minute). F11 toggles fullscreen."
