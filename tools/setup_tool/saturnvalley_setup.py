"""Entry point of saturnvalley-setup: `ebtools build-pack` as a standalone program.

    saturnvalley-setup ROM OUT

The game (port/unix, EB_RUNTIME_ASSETS) runs this on first launch to build its
asset pack from the player's ROM. Frozen with PyInstaller by build.py.
"""

import sys

from ebtools.cli.build_pack import build_pack


def main() -> None:
    args = sys.argv[1:]
    if len(args) != 2 or args[0] in ("-h", "--help"):
        print("usage: saturnvalley-setup ROM OUT", file=sys.stderr)
        sys.exit(2)
    from pathlib import Path

    build_pack(Path(args[0]), Path(args[1]))


if __name__ == "__main__":
    main()
