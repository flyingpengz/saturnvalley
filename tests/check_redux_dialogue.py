"""Run with Debug Saves/locations.srm after setting up the isolated Windows build.

Uses slot 1 of a scratch copy and the default speaker-label setting. Never
point this at a player profile. Dad's record command writes a real test save.
"""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "port/unix/build/isolated/earthbound.exe"
LOAD = [
    "until in:SELECTION_MENU 2000 START|-",
    "wait 15",
    "press A",
    "wait 120",
    "press A",
    "wait 120",
    "until idle 1000",
    "wait 30",
    "state loaded",
]
TALK = ["press A", "wait 30", "press A"]
IDLE = ["until idle 2500 advance", "state finished"]
MENU = ["until in:SELECTION_MENU 2000 advance", "wait 15", "text"]
PHONE = ["flag 199 1", "flag 200 1", "flag 73 0", "teleport 664 384 0", "20 UP"] + TALK + MENU


def run(folder, game, name, steps, titles=(), *, boot=LOAD):
    script = folder / f"{game}-{name}.play"
    script.write_text("\n".join(boot + steps) + "\n", encoding="ascii")
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", game, "--headless", "--no-mods", "--input", script],
        cwd=folder,
        capture_output=True,
        text=True,
        timeout=45,
    )
    trace = proc.stdout + proc.stderr
    script.with_suffix(".log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and not re.search(r"ERR |TIMEOUT|WARNING|FATAL", trace), script
    assert len(re.findall(r"STATE finished .*idle=yes", trace)) == steps.count("state finished"), script
    labels = re.findall(r"WIN w1\*? \[(.*?)\]", trace)
    if "teleport 664 384 0" in steps:
        assert "[Call:]" in trace, script
    assert list(dict.fromkeys(labels)) == (list(titles) if game == "redux" else []), (script, labels)
    print(game, name, "passed")
    return trace


def check(game, folder, save, seed):
    def reset():
        save.write_bytes(seed)

    # Start at file select with empty SRAM, pick default names and walk
    # through both doors. The first conversation with Mom sends Ness upstairs.
    save.write_bytes(bytes(len(seed)))
    source = (ROOT / "playtest/autodiff/new-game.play").read_text(encoding="utf-8")
    naming = [
        cmd.strip()
        for line in source.split("---", 1)[1].splitlines()
        if line.strip() and not line.startswith("#")
        for cmd in line.split(";")
    ]
    opening = naming + [
        "state bedroom",
        "until in:DOOR_TRANSITION 200 LEFT",
        "until idle 450 advance",
        "state hall",
        "until in:DOOR_TRANSITION 240 LEFT",
        "until idle 650 advance",
        "state stairs",
        "31 DOWN+RIGHT",
        "200 RIGHT",
    ]
    trace = run(folder, game, "opening", opening + TALK + ["wait 130", "text"] + IDLE, ["Mom"], boot=LOAD[:2])
    for stage, pos in (
        ("bedroom", "8120,1106"),
        ("hall", "7656,1000"),
        ("stairs", "7472,336"),
        ("finished", "8120,1104"),
    ):
        assert re.search(rf"STATE {stage} .*pos=\({pos}\)", trace), stage

    for name, flags, pos, walk in [
        ("Ness", [], "6032 4096", 20),
        ("Paula", [13], "6984 9816", 20),
        ("Jeff", [73, 628], "400 7672", 12),
        ("Poo", [637], "6848 8328", 20),
    ]:
        reset()
        setup = ["flag 11 1"] + [f"flag {flag} {int(flag != 13)}" for flag in flags]
        steps = setup + [f"teleport {pos} 0", f"{walk} UP"] + TALK + ["wait 115", "text"] + IDLE
        run(folder, game, name, steps, [name])

    reset()
    run(
        folder,
        game,
        "mom-tracy",
        PHONE + ["press DOWN", "wait 10", "press A", "wait 180", "text"] + MENU + ["press B"] + IDLE,
        ["Mom", "Tracy"],
    )
    # Postgame phone branches must hang up without showing the save or delivery menu.
    for parent in ("Mom", "Dad"):
        reset()
        postgame = ["flag 73 1" if step == "flag 73 0" else step for step in PHONE]
        choose = ["press DOWN", "wait 10"] if parent == "Mom" else []
        trace = run(
            folder, game, "postgame-" + parent, postgame + choose + ["press A", "wait 180", "text"] + IDLE, [parent]
        )
        assert "Record  " not in trace and "Pick-up  Delivery" not in trace
        assert save.read_bytes() == seed

    # Real Paula conversation, badge handoff and repeat interaction. Stage
    # Carpainter's defeat and cabin key, then use the key through Goods.
    reset()
    meet = ["flag 11 1", "flag 73 0", "flag 13 0", "flag 68 0", "flag 86 0", "teleport 6984 9816 0", "20 UP"]
    speak = TALK + ["wait 120", "text"] + IDLE + ["flag 86", "flag 13"]
    key = ["flag 68 1", "give 171"] + TALK + MENU + ["press A"] + IDLE
    goods = [
        "teleport 7000 9832 0",
        "16 UP",
        "press A",
        "wait 25",
        "press RIGHT",
        "wait 10",
        "press A",
        "wait 35",
        "text",
        "press DOWN",
        "wait 10",
        "press A",
        "wait 25",
        "press A",
        "wait 160",
        "text",
    ]
    recruit = meet + speak * 2 + key + goods + IDLE + ["flag 13"]
    dad = PHONE + ["press A"] + MENU + ["press A"] + MENU + ["press A"] + IDLE
    trace = run(folder, game, "rescue-record", recruit + dad, ["Paula", "Dad"])
    assert trace.count("FLAG 86 = 1") == 2 and trace.count("FLAG 13 = 0") >= 2
    assert "FLAG 13 = 1" in trace and "2:Paula" in trace
    assert trace.count("Franklin badge]") == 1
    assert save.read_bytes() != seed
    trace = run(folder, game, "reload", ["state finished", "flag 13", "flag 86"])
    assert "2:Paula" in trace and "FLAG 13 = 1" in trace and "FLAG 86 = 1" in trace
    assert "pos=(664,368)" in trace, trace[-400:]


if __name__ == "__main__":
    seed = Path(sys.argv[1]).read_bytes()
    folder = Path(tempfile.mkdtemp(dir=EXE.parent, prefix="dialogue-"))
    print(folder)
    for game in ("earthbound", "redux"):
        info = subprocess.check_output([EXE, "--game", game, "--profile-info"], cwd=folder, text=True)  # noqa: S603
        paths = dict(line.split("=", 1) for line in info.splitlines())
        if Path(paths["pack"]).resolve().parent.parent.name != "SaturnValleyQA37fccf":
            raise RuntimeError("Requires the SV_ISOLATED_TEST build")
        save = (folder / paths["save"]).resolve()
        if save.parent not in (folder, Path(paths["pack"]).resolve().parent):
            raise RuntimeError("Unexpected scratch save location")
        if game == "redux":
            # Run the dispatcher-level tests with synthetic commands as well.
            build = ROOT / "tests/c/build/runtime"
            subprocess.run(  # noqa: S603
                ["cmake", "-S", ROOT / "tests/c", "-B", build, "-DEB_RUNTIME_ASSETS=ON", "-DCMAKE_BUILD_TYPE=Release"],  # noqa: S607
                check=True,
                stdout=subprocess.DEVNULL,
            )
            subprocess.run(  # noqa: S603
                ["cmake", "--build", build, "--target", "redux_commands_test"],  # noqa: S607
                check=True,
                stdout=subprocess.DEVNULL,
            )
            subprocess.run([build / "redux_commands_test.exe", paths["pack"]], cwd=folder, check=True)  # noqa: S603
        original = save.read_bytes() if save.exists() else seed
        try:
            check(game, folder, save, seed)
        finally:
            save.write_bytes(original)
