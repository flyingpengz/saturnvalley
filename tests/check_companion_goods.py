"""Run with EB_BIN and EB_PACK like check_earthbound_views."""

import tempfile
from pathlib import Path

from check_earthbound_views import BOOT, run

with tempfile.TemporaryDirectory() as folder:
    for context in (0, 1):
        trace = run(
            Path(folder),
            "400x224",
            [
                *BOOT,
                "wait 12",
                "flag 11 1",
                "teleport 416 10032 2",
                "wait 25",
                "until idle 600",
                f"setting gameplay.context_action {context}",
                "give 202 1",
                "aux GOODS",
                "wait 35",
                "state inventory",
                "text",
                "press B",
                "wait 28",
                "press B",
                "wait 35",
                "state back",
                "aux PSI",  # nobody has any yet
                "wait 45",
                "state psi",
                "aux EQUIP",
                "wait 45",
                "text",
                *["press B", "wait 30"] * 4,
                "state after-equip",
            ],
        )
        assert "MENU w2| >[ATM card] [Town map]" in trace, trace[-1200:]
        assert any("STATE back " in line and "modes=[OVERWORLD] idle=yes" in line for line in trace.splitlines()), (
            trace[-1200:]
        )
        for name in ("psi", "after-equip"):
            assert any(
                f"STATE {name} " in line and "modes=[OVERWORLD] idle=yes" in line for line in trace.splitlines()
            ), name
        assert "MENU w6| >[  Weapon]" in trace, trace[-1200:]
print("Goods and Equip shortcuts and return passed with both interaction modes")
