"""Entry point of saturnvalley-setup: `ebtools build-pack` as a standalone program.

    saturnvalley-setup ROM OUT [REDUX_OUT [--redux-only]] [--native-redux] [--progress]

The game (port/unix, EB_RUNTIME_ASSETS) runs this on first launch to build the
EarthBound pack and, when REDUX_OUT is given, the built-in MaternalBound Redux
pack from the player's ROM. No Redux patch or separate download is needed.
--native-redux, which the game passes, writes the native RDX2 pack from the
bundled upstream patch. An old preview pack and its save are copied aside first.
--progress, for the game's --prepare, prints lines a launcher can show.
Frozen with PyInstaller by build.py.
"""

import sys

from ebtools.cli.build_pack import build_pack


def main() -> None:
    args = sys.argv[1:]
    native = "--native-redux" in args
    if native:
        args.remove("--native-redux")
    progress = "--progress" in args
    if progress:
        args.remove("--progress")
        # Launchers read UTF-8, which a pipe on Windows doesn't get by default
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    repair = len(args) == 4 and args[-1] == "--redux-only"
    if repair:
        args.pop()
    if len(args) not in (2, 3) or args[0] in ("-h", "--help"):
        print(
            "usage: saturnvalley-setup ROM OUT [REDUX_OUT [--redux-only]] [--native-redux] [--progress]",
            file=sys.stderr,
        )
        from ebtools.cli.build_pack import resources_root
        from ebtools.redux_pack import bundled_patch

        print(f"Redux patch: {'bundled' if bundled_patch(resources_root()) else 'missing'}", file=sys.stderr)
        sys.exit(2)
    from pathlib import Path

    build_pack(
        Path(args[0]),
        Path(args[1]),
        redux_only=repair,
        redux_out=Path(args[2]) if len(args) == 3 else None,
        native_redux=native,
        progress=progress,
    )


if __name__ == "__main__":
    main()
