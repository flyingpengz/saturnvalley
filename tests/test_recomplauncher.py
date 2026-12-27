"""recomplauncher.json has to name settings, options and files the game really has."""

import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLATFORM = ROOT / "port/unix/platform"
MANIFEST = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))

ENUMS = {"SCALING_AUTO": -1, "ASPECT_AUTO": -1, "ASPECT_DEFAULT": -1}


def settings_in_source():
    """Map "video/fullscreen" to (default, min, max), with None for a value that isn't a plain number."""
    source = (PLATFORM / "sdl2_settings.c").read_text(encoding="utf-8")
    pattern = (
        r'\{"([a-z_]+)\.([a-z_]+)", "[^"]*", (?:"[^"]*"|NULL|ASPECT_TAB), SETTING_\w+,\s*([^,]+),\s*([^,]+),\s*([^,]+),'
    )

    def number(text):
        text = text.strip()
        return int(text) if re.fullmatch(r"-?\d+", text) else ENUMS.get(text)

    return {f"{m[1]}/{m[2]}": tuple(number(m[i]) for i in (3, 4, 5)) for m in re.finditer(pattern, source)}


def test_settings_exist():
    source = settings_in_source()
    configs = {config["id"] for config in MANIFEST["config"]}
    assert len({s["id"] for s in MANIFEST["settings"]}) == len(MANIFEST["settings"])
    for setting in MANIFEST["settings"]:
        assert setting["in"] in configs
        if "slider" in setting:
            slider = setting["slider"]
            values = [(slider["key"], slider["min"]), (slider["key"], slider["max"])]
        else:
            values = [(key, int(v)) for choice in setting["choices"] for key, v in choice["set"].items()]
        for key, value in values:
            _, low, high = source[key]
            assert low is None or value >= low, (setting["id"], value)
            assert high is None or value <= high, (setting["id"], value)
        for key, value in setting["defaults"].items():
            assert source[key][0] is None or int(value) == source[key][0], setting["id"]


def test_options_exist():
    main = (ROOT / "port/unix/main.c").read_text(encoding="utf-8")
    args = MANIFEST["prepare"]["args"] + MANIFEST["start"]["args"]
    for game in MANIFEST["games"]:
        args += game["args"]
        assert f'"{game["args"][1]}"' in main
    for arg in args:
        if arg.startswith("--"):
            option = arg.split("=")[0] + ("=" if "=" in arg else "")
            assert f'argv[i], "{option}"' in main, arg


def test_files_are_the_games():
    names = "".join(
        (PLATFORM / f"sdl2_{part}.c").read_text(encoding="utf-8")
        for part in ("profile", "backups", "randomizer", "enemy_book", "boss_rush", "crash")
    )
    paths = MANIFEST["prepare"]["done"] + MANIFEST["saves"]
    paths += [place["path"] for places in MANIFEST["folders"].values() for place in places]
    paths += [place["path"] for config in MANIFEST["config"] for place in config["file"]]
    for path in paths:
        assert path.startswith("{data}/"), path
        for part in path.rstrip("*").split("/")[1:]:
            assert part in names, path
    # Every game's own saves are among the release's
    assert MANIFEST["saves"] == [path for game in MANIFEST["games"] for path in game["saves"]]


def test_in_every_download():
    """The programs it starts are the ones the packaging scripts make, and both ship the file."""
    unix = (ROOT / "tools/package_unix.sh").read_text(encoding="utf-8")
    windows = (ROOT / "tools/package_windows.py").read_text(encoding="utf-8")
    assert MANIFEST["start"]["program"] == MANIFEST["prepare"]["program"]
    exe, *others = MANIFEST["start"]["program"]
    assert f'"{exe}"' in windows
    assert '"recomplauncher.json"' in windows
    for name in others:
        assert f"/{name}" in unix
    assert unix.count("$root/recomplauncher.json") == 2  # the AppImage and the Mac folder
