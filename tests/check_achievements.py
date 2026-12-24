"""Sign in to a stand-in RetroAchievements server and unlock its achievements.

    python tests/check_achievements.py [SHOT_DIR]

Needs the isolated build, EB_PACK and SV_PLAYTEST_SAVES, like check_backups_menu.py.
Nothing here reaches the real server. An isolated build only talks to the address in
SATURNVALLEY_RA_HOST. With SHOT_DIR it keeps the pictures.
"""

import http.server
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import threading
import urllib.parse
import zlib
from pathlib import Path

from check_cheats import SAVE
from check_cheats_menu import key, shot, tab
from check_redux_dialogue import EXE, LOAD, playtest_saves

MORE_TAB = 7
ROM_HASH = "a864b2e5c141d2dec1c4cbed75a42a85"
NAME, PASSWORD, TOKEN = "Tester", 'p"a\\s&s%1', "secret-token"  # noqa: S105


def flag(number):
    """The achievement for an event flag that turns on."""
    bit = f"0x{'MNOPQRST'[(number - 1) % 8]}{0x9C08 + (number - 1) // 8:06x}"
    return f"d{bit}=0_{bit}=1"


ACHIEVEMENTS = {
    1: ("A flag turns on", flag(1001)),
    2: ("Already true at sign-in", "0xX009831>=1"),  # the wallet; counts once a save loads after sign-in
    3: ("Needs what the port lacks", "0xH01f000=1"),
    4: ("Fight group 369", "0x 004a8c=369_0x 009643=1_0xH009fac>0"),
    5: ("Only true in the quick save", flag(1002)),
    6: ("While a cheat is on", flag(1003)),
    7: ("Ness\u2019s level, \u201cread\u201d from the save", "0xH0099d3>1_" + flag(1001)),
}


def png():
    """A 64 by 64 square, red over blue."""
    rows = b"".join(b"\0" + (b"\xe0\x20\x20" if y < 32 else b"\x20\x20\xe0") * 64 for y in range(64))
    chunks = (b"IHDR", struct.pack(">IIBBBBB", 64, 64, 8, 2, 0, 0, 0)), (b"IDAT", zlib.compress(rows)), (b"IEND", b"")
    return b"\x89PNG\r\n\x1a\n" + b"".join(
        struct.pack(">I", len(d)) + n + d + struct.pack(">I", zlib.crc32(n + d)) for n, d in chunks
    )


class Server(http.server.ThreadingHTTPServer):
    def __init__(self):
        super().__init__(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.server_port}"
        self.calls, self.agents, self.unlocked = [], set(), []

    def answer(self, call):
        self.calls.append(call)
        kind = call.get("r")
        if kind == "login2":
            if call.get("p") != PASSWORD and call.get("t") != TOKEN:
                return 401, {"Success": False, "Code": "invalid_credentials", "Error": "Invalid user/password."}
            return 200, {"Success": True, "User": NAME, "Token": TOKEN, "Score": 0, "SoftcoreScore": 5, "Messages": 0}
        if call.get("t") != TOKEN:
            return 401, {"Success": False, "Code": "expired_token", "Error": "Expired token"}
        if kind == "achievementsets":
            known = call.get("m") == ROM_HASH
            badge = {"BadgeURL": f"{self.url}/Badge/1.png", "BadgeLockedURL": f"{self.url}/Badge/1_lock.png"}
            items = [
                {"ID": n, "Title": title, "Description": f"About {title}.", "Flags": 3, "Points": 5, "MemAddr": trigger}
                | {"Author": "x", "BadgeName": "1", "Created": 1, "Modified": 1, **badge}
                for n, (title, trigger) in ACHIEVEMENTS.items()
            ]
            icon = {"ImageIconUrl": f"{self.url}/Images/1.png"}
            one = {"AchievementSetId": 1, "GameId": 264, "Title": None, "Type": "core", **icon}
            one |= {"Achievements": items if known else [], "Leaderboards": []}
            game = {"GameId": 264 if known else 0, "Title": "EarthBound", "ConsoleId": 3, **icon}
            return 200, {"Success": True, **game, "RichPresenceGameId": 264, "RichPresencePatch": "", "Sets": [one]}
        if kind == "startsession":
            unlocks = [{"ID": n, "When": 1} for n in self.unlocked]
            return 200, {"Success": True, "Unlocks": unlocks, "HardcoreUnlocks": [], "ServerNow": 2}
        if kind == "awardachievement":
            self.unlocked.append(int(call["a"]))
            return 200, {"Success": True, "Score": 0, "SoftcoreScore": 10, "AchievementID": int(call["a"])} | {
                "AchievementsRemaining": len(ACHIEVEMENTS) - len(self.unlocked)
            }
        return 200, {"Success": True}


class Handler(http.server.BaseHTTPRequestHandler):
    def reply(self, status, body, kind):
        self.server.agents.add(self.headers.get("User-Agent"))
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        self.reply(200, png(), "image/png")

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"])).decode()
        status, answer = self.server.answer(dict(urllib.parse.parse_qsl(body, keep_blank_values=True)))
        self.reply(status, json.dumps(answer).encode(), "application/json")

    def log_message(self, *_):
        pass


OPEN = [*key("F1"), "wait 10", *tab(MORE_TAB), *key("Down", 2)]


def sign_in(password, name):
    """Type both by keyboard. Enter goes from the name to the password, then signs in."""
    return [*key("Return"), "wait 3", *shot("sign-in")] + [
        *(["key Return", "wait 3", f"typetext {NAME}", "wait 3", *key("M"), *key("Return")] if name else key("Down")),
        *([] if name else key("Return")),
        "wait 3",
        f"typetext {password}",
        "wait 3",
        *shot("typed"),
        *key("Return"),
        "wait 90",
    ]


CLOSE = [*key("Escape", 3), "wait 10"]
FIRST = [
    "flag 1002 1",
    "key F6",  # a quick save with the flag on
    "wait 60",
    "flag 1002 0",
    *OPEN,
    *sign_in("wrong", True),
    *shot("refused"),
    *key("Escape"),
    *sign_in(PASSWORD, False),
    *shot("list"),
    *key("Down", 3),
    *shot("list-help"),
    *CLOSE,
    "wait 420",
    "flag 1001 1",
    "wait 60",
    *shot("popup"),
    "wait 700",
    "key F7",
    "wait 90",
]
# A new launch signs in by itself
BATTLE = ["wait 60", "flag 11 0", "heal", "teleport 864 8480 4", "wait 30", "egroup 369", "until battle 90 LEFT"]
BATTLE += ["wait 400", "state battle"]
SECOND = ["wait 120", "flag 11 1", "money 100", "setting cheats.infinite_pp 1", "wait 30", "flag 1003 1", "wait 60"]
SECOND += [*OPEN, *key("Return"), "wait 10", *shot("cheat"), *CLOSE]
SIGN_OUT = ["wait 120", *OPEN, *key("Return"), "wait 10", *key("Up"), *shot("sign-out")]
SIGN_OUT += [*key("Return"), "wait 30", *shot("signed-out")]


def run(work, name, steps, server, game="earthbound"):
    script = work / f"{name}.play"
    script.write_text("\n".join(["setting ui.menu_hint_shown 1", *LOAD, *steps, "quit", ""]), encoding="ascii")
    env = {**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "XDG_DATA_HOME": str(work / "data")}
    env["SATURNVALLEY_RA_HOST"] = server.url
    pack = os.environ["REDUX_PACK" if game == "redux" else "EB_PACK"]
    command = [EXE, "--game", game, "--no-mods", "--pack", pack, "--input", script]
    proc = subprocess.run(command, cwd=work, env=env, capture_output=True, text=True, timeout=120)  # noqa: S603
    trace = proc.stdout + proc.stderr
    (work / f"{name}.log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and not re.search(r"ERR |TIMEOUT|FATAL", trace), (name, trace[-3000:])
    return trace


def main():
    work = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="achievements-"))
    work.mkdir(parents=True, exist_ok=True)
    print("logs in", work)
    (work / "data").mkdir(exist_ok=True)
    (work / "earthbound.srm").write_bytes((playtest_saves() / SAVE / "earthbound.srm").read_bytes())
    server = Server()
    threading.Thread(target=server.serve_forever, daemon=True).start()

    trace = run(work, "first", FIRST, server)
    assert sorted(server.unlocked) == [1, 7], server.unlocked
    assert "0 of 7 unlocked, 1 not possible here" in trace, trace[-3000:]
    run(work, "battle", BATTLE, server)
    assert sorted(server.unlocked) == [1, 2, 4, 7], server.unlocked
    awards = [c for c in server.calls if c["r"] == "awardachievement"]
    assert all(c["h"] == "0" for c in awards), awards  # casual, never hardcore
    assert server.agents and all(
        re.fullmatch(r"SaturnValley/\d+\.\d+\.\d+ \(\w+\) rcheevos/[\d.]+", a) for a in server.agents
    ), server.agents
    (kept,) = (work / "data").rglob("achievements.ini")
    assert kept.read_text() == f"user={NAME}\ntoken={TOKEN}\n"
    assert os.name == "nt" or kept.stat().st_mode & 0o777 == 0o600
    assert not any(PASSWORD in f.read_text(errors="replace") for f in (work / "data").rglob("*") if f.is_file())

    server.calls.clear()
    trace = run(work, "second", SECOND, server)
    assert "4 of 7 unlocked" in trace, trace[-3000:]
    assert [c for c in server.calls if c["r"] == "login2" and "p" not in c]
    assert not [c for c in server.calls if c["r"] == "awardachievement"], "a cheat was on"

    for settings in (work / "data").rglob("settings.ini"):
        settings.write_text(re.sub(r"(infinite_pp\s*=\s*)1", r"\g<1>0", settings.read_text()))
    run(work, "sign-out", SIGN_OUT, server)
    assert not kept.exists()
    server.calls.clear()
    run(work, "signed-out", ["wait 60", *OPEN, *CLOSE], server)
    assert not server.calls, "signed out, so nothing is sent"
    server.shutdown()
    print("ok")


if __name__ == "__main__":
    main()
