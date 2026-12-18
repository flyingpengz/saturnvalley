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

    Everything it prints is also written to setup-log.txt in -Dir, and the window
    stays open if a step fails, so the error can be read and sent along.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File setup-windows.ps1
    powershell -ExecutionPolicy Bypass -File setup-windows.ps1 -Dir D:\SaturnValley -Branch main
    powershell -ExecutionPolicy Bypass -File setup-windows.ps1 -Bundle G:\SaturnValley\saturnvalley.bundle
#>
param(
    [string]$Dir = "$HOME\SaturnValley",
    [string]$Branch = "main",
    [string]$Repo = "https://github.com/flyingpengz/saturnvalley.git",
    [int]$Width = 400,
    [int]$Height = 224,
    [string]$Bundle = "",  # clone from a git bundle file (e.g. on a flash drive) instead of GitHub
    [switch]$UpdateMsys2   # also run a full MSYS2 upgrade (pacman -Syu) on an existing install
)

$ErrorActionPreference = "Stop"
$Msys = "C:\msys64"
$script:CurrentStep = "starting"

function Step($msg) {
    $script:CurrentStep = $msg
    Write-Host "`n==> $msg" -ForegroundColor Cyan
}

# Run a native program and fail on a non-zero exit code. Windows PowerShell 5.1 turns
# anything a program writes to stderr (git's "Cloning into...", pacman's progress) into
# an error under "Stop" in some hosts (ISE, VS Code, redirected output), so it is
# relaxed to "Continue" just for the call and the exit code decides instead.
# A plain function (no param block), so flags like -C and -lc pass through untouched.
function Run {
    $Exe = $args[0]
    $Rest = @($args | Select-Object -Skip 1)
    $old = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try { & $Exe @Rest 2>&1 | ForEach-Object { "$_" } | Out-Host; $code = $LASTEXITCODE }
    finally { $ErrorActionPreference = $old }
    if ($code -ne 0) { throw "'$Exe $($Rest -join ' ')' failed with exit code $code" }
}

function Refresh-Path {
    $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" +
                [Environment]::GetEnvironmentVariable("Path", "User")
}

function Ensure-Winget($id, $check) {
    if (& $check) { Write-Host "  $id already installed"; return }
    Write-Host "  installing $id"
    $old = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try { winget install --id $id -e --silent --accept-package-agreements --accept-source-agreements 2>&1 | Out-Host; $code = $LASTEXITCODE }
    finally { $ErrorActionPreference = $old }
    Refresh-Path
    if (-not (& $check)) {
        throw "winget install $id failed (exit code $code). On a managed work PC this usually means " +
              "the install needs admin rights or winget is blocked by policy. Install $id by hand, then run this again."
    }
}

function Msys($cmd) {
    $env:MSYSTEM = "UCRT64"
    $env:CHERE_INVOKING = "1"
    Run "$Msys\usr\bin\bash.exe" -lc $cmd
}

New-Item -ItemType Directory -Force -Path $Dir | Out-Null
$log = Join-Path $Dir "setup-log.txt"
try { Start-Transcript -Path $log -Force | Out-Null } catch { $log = $null }

try {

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
# The first pass updates the MSYS2 runtime and kills its own shell, so its exit code is
# ignored; the second pass must succeed.
if ($freshMsys -or $UpdateMsys2) {
    Step "Updating MSYS2 itself"
    try { Msys "pacman -Syu --noconfirm" } catch { Write-Host "  (first pass ended early, as expected)" }
    Start-Sleep -Seconds 3
    Msys "pacman -Syu --noconfirm"
}

Step "Installing MSYS2 packages"
Msys "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-SDL2"

Step "Getting the code into $Dir\saturnvalley"
$src = Join-Path $Dir "saturnvalley"
$from = if ($Bundle) { (Resolve-Path $Bundle).Path } else { $Repo }
if ($from -like "https://github.com/*") {
    Write-Host "  The repository is private: if a GitHub sign-in window opens, sign in as the repo owner."
}
if (Test-Path (Join-Path $src ".git")) {
    if ($Bundle) { Run git -C $src fetch $from "+refs/heads/*:refs/remotes/origin/*" }
    else         { Run git -C $src fetch origin }
    Run git -C $src checkout $Branch
    Run git -C $src merge --ff-only "origin/$Branch"
} else {
    Run git clone $from $src
    Run git -C $src checkout $Branch
}
Run git -C $src submodule update --init

Step "Python tools (uv venv + ebtools + PyInstaller)"
Push-Location $src
try {
    # Keep a working .venv as it is (replacing its python.exe fails while anything is
    # using it). A missing or broken one is deleted and made again; uv downloads a
    # Python if none is installed.
    $venvPy = Join-Path $src ".venv\Scripts\python.exe"
    $venvOk = $false
    if (Test-Path $venvPy) {
        $old = $ErrorActionPreference; $ErrorActionPreference = "Continue"
        try { & $venvPy -c "import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)" 2>&1 | Out-Null; $venvOk = ($LASTEXITCODE -eq 0) }
        catch { $venvOk = $false }
        finally { $ErrorActionPreference = $old }
    }
    if ($venvOk) {
        Write-Host "  using existing .venv"
    } else {
        if (Test-Path (Join-Path $src ".venv")) {
            Write-Host "  .venv is missing its Python or broken: making it again"
            try { Remove-Item -Recurse -Force (Join-Path $src ".venv") }
            catch {
                throw "Could not delete $src\.venv ($($_.Exception.Message)). Close anything using it " +
                      "(saturnvalley-setup.exe, python, an editor or terminal in that folder), then run this again."
            }
        }
        Run uv venv --python 3.13
    }
    Run uv pip install -e . pyinstaller

    Step "Building earthbound.exe (${Width}x${Height})"
    $unixSrc = (& "$Msys\usr\bin\cygpath.exe" -u $src).Trim()
    Msys "cd '$unixSrc/port/unix' && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DEB_VIEWPORT_WIDTH=$Width -DEB_VIEWPORT_HEIGHT=$Height && cmake --build build"

    Step "Building saturnvalley-setup.exe"
    Run uv run --no-sync python tools/setup_tool/build.py --dest port/unix/build
} finally {
    Pop-Location
}

$build = Join-Path $src "port\unix\build"
$exe = Join-Path $build "earthbound.exe"
if (-not (Test-Path $exe)) { throw "Build finished but $exe is missing" }

Step "Copying runtime DLLs next to the game"
# Every MSYS2 DLL the game links to (ldd follows them all, e.g. libstdc++ for the
# ImGui menu), plus SDL3.dll, which SDL2 (sdl2-compat) loads at runtime and ldd can't see.
$unixBuild = (& "$Msys\usr\bin\cygpath.exe" -u $build).Trim()
Msys ("cd '$unixBuild' && " + '{ ldd earthbound.exe; [ -e /ucrt64/bin/SDL3.dll ] && ldd /ucrt64/bin/SDL3.dll; } ' +
      '| awk ''$3 ~ /^\/ucrt64\// {print $3}'' | sort -u | while read -r d; do echo $d; cp -f $d .; done; ' +
      '[ -e /ucrt64/bin/SDL3.dll ] && cp -f /ucrt64/bin/SDL3.dll .; true')
# Fallback in case ldd missed one.
foreach ($dll in "SDL2.dll", "SDL3.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll", "libiconv-2.dll") {
    $from = Join-Path "$Msys\ucrt64\bin" $dll
    if ((Test-Path $from) -and -not (Test-Path (Join-Path $build $dll))) { Copy-Item $from $build -Force }
}

Write-Host "`nDone." -ForegroundColor Green
Write-Host "Game: $exe"
Write-Host "Next: copy your own EarthBound (USA) ROM (.sfc/.smc) into $build and launch earthbound.exe."
Write-Host "First launch builds the game data from it (about a minute). F11 toggles fullscreen."

} catch {
    Write-Host ""
    Write-Host "SETUP FAILED during: $script:CurrentStep" -ForegroundColor Red
    Write-Host "$_" -ForegroundColor Red
    if ($log) { Write-Host "Full log: $log" -ForegroundColor Yellow }
    $failed = $true
} finally {
    if ($log) { try { Stop-Transcript | Out-Null } catch {} }
}

if ($failed) {
    Read-Host "Press Enter to close"
    exit 1
}
