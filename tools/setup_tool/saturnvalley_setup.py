"""Entry point of saturnvalley-setup: `ebtools build-pack` as a standalone program.

    saturnvalley-setup ROM OUT [REDUX_OUT [--redux-only]]

The game (port/unix, EB_RUNTIME_ASSETS) runs this on first launch to build the
EarthBound pack and, when REDUX_OUT is given, the built-in MaternalBound Redux
pack from the player's ROM. No Redux patch or separate download is needed.
Frozen with PyInstaller by build.py.
"""

import sys

from ebtools.cli.build_pack import build_pack


def main() -> None:
    args = sys.argv[1:]
    repair = len(args) == 4 and args[-1] == "--redux-only"
    if repair:
        args.pop()
    if len(args) not in (2, 3) or args[0] in ("-h", "--help"):
        print("usage: saturnvalley-setup ROM OUT [REDUX_OUT [--redux-only]]", file=sys.stderr)
        sys.exit(2)
    from pathlib import Path

    build_pack(
        Path(args[0]),
        Path(args[1]),
        redux_only=repair,
        redux_out=Path(args[2]) if len(args) == 3 else None,
    )


if __name__ == "__main__":
    main()
