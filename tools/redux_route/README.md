# Redux route tools (QA only)

Helpers for writing controller-only story routes. They drive the isolated QA
build (`port/unix/build/isolated`) and use two input-script commands added
for this: `colmap X0 Y0 X1 Y1 PATH` (dump map collision) and
`until x<N|x>N|y<N|y>N MAX DIR` (walk until the leader passes a coordinate
or a battle starts). Set `REDUX_PACK` to a native Redux pack.

| Script | What it does |
| --- | --- |
| `explore.py NAME 'steps'` | Restore snapshot NAME from the work folder, play steps, print states and text. `snap X` saves a new one. |
| `plan.py COL X0,Y0 X1,Y1 [margin] [blockfile]` | Shortest walk on a colmap dump, as `until` lines. |
| `autoroute.py SNAP PREFIX GX,GY OUT` | Repeat plan, play, fight (`until idle N A|-`) and replan until Ness reaches the goal; write the finished deterministic steps. |
| `colview.py COL OUT.png [x,y ...]` | Picture of a dump with marked points. |
| `npcpos.py ID...` / `doors.py dest|src X0 Y0 X1 Y1` | World positions of NPCs and doors from the pinned upstream YAML. |

Snapshots live in the isolated QA profile's `snaps` folder (see
`--profile-info`). Make the first one by appending `snap NAME` to an
existing route. `autoroute.py` keeps its dumps in
`port/unix/build/isolated/route-work` (`REDUX_ROUTE_WORK` overrides). A generated route is plain input-script
text: review it, strip `state wN` lines and add it under `playtest/scripts`.
