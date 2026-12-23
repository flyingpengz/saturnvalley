"""Open every Redux shop, compare its stock with upstream and buy one item.

    REDUX_PACK=pack.svpack python tests/check_redux_shops.py PROJECT

PROJECT is the pinned Redux Project directory (ee106660). Needs the
SV_ISOLATED_TEST build. Scripts run by address with `say`, so finding each
vendor on the map is not covered. The run swaps the shared QA save, so do not
run it beside another scene test.
"""

import re
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

from check_redux_asmcalls import EXE, PACK, PICK, run

MONEY = 9999
FIRST = 0xF5B73E  # ShopMain.l_0xc5d24b; entries follow in order.


def read_shops(project):
    """Return (shop, kind, address, table rows it can open) from ShopMain.ccs."""
    source = (project / "ccscript/shops/ShopMain.ccs").read_text(encoding="utf-8")
    menus = {}
    for shop, label in re.findall(r"^\s*goto_if_flag\(FLG_SHOP_(\d+), (l_0x\w+)\)", source, re.M):
        body = re.search(rf"^{label}:(.*?)(?=^l_0x|\Z)", source, re.S | re.M)[1]
        menus[int(shop)] = [int(row) for row in re.findall(r"do_shop_menu\((\d+)\)", body)]
    shops = []
    address = FIRST
    for body in re.findall(r"^l_0xc5d[2-5]\w\w:(.*?)^\s*eob", source, re.S | re.M):
        flags = re.findall(r"^\s*set\((\w+)\)", body, re.M)
        shop = int(re.fullmatch(r"FLG_SHOP_(\d+)", flags[0])[1])
        shops.append((shop, re.search(r"(BuySell|NoSell|OneItem)_Shop", body)[1], address, menus[shop]))
        address += 12 + 6 * (len(flags) - 1)  # One 3-byte set and unset per flag.
    assert [shop[0] for shop in shops] == list(range(1, 59))
    return shops


def read_stock(project):
    ccs = project / "ccscript"
    ids = dict(re.findall(r"define\s+(\w+)\s*=\s*(\d+)", (ccs / "definitions/items.ccs").read_text(encoding="utf-8")))
    ids["NONE"] = "0"
    source = (ccs / "expansion/expand_shops.ccs").read_text(encoding="utf-8").split("NewShopTable:", 1)[1]
    rows = [
        [int(ids[name.strip()]) for name in row.split(",")] for row in re.findall(r"ShopDefinition\(([^)]*)\)", source)
    ]
    items, item = {}, None
    for line in (project / "item_configuration_table.yml").read_text(encoding="utf-8").splitlines():
        if match := re.match(r"(\d+):", line):
            item = items.setdefault(int(match[1]), {})
        elif match := re.match(r"  (Name|Type): (.*)", line):
            item[match[1]] = match[2].strip().strip("'\"").replace("`", "_")
    return [[value for value in row if value] for row in rows], items


def pick_row(stock, items):
    """Prefer an item that cannot be equipped: gear Ness can't wear asks again."""
    return next((i for i, item in enumerate(stock) if int(items[item]["Type"]) & 0x30 != 0x10), 0)


def main():
    if not PACK:
        sys.exit("Set REDUX_PACK to a pack built by ebtools/redux_pack.py")
    project = Path(sys.argv[1])
    shops = read_shops(project)
    rows, items = read_stock(project)
    folder = Path(tempfile.mkdtemp(dir=EXE.parent, prefix="shops-"))
    print(folder)
    info = subprocess.check_output([EXE, "--game", "redux", "--profile-info"], cwd=folder, text=True)  # noqa: S603
    paths = dict(line.split("=", 1) for line in info.splitlines())
    if not Path(paths["pack"]).resolve().parent.parent.name.startswith("SaturnValleyQA"):
        raise RuntimeError("Requires the SV_ISOLATED_TEST build")
    save = (folder / paths["save"]).resolve()
    original = save.read_bytes() if save.exists() else None
    try:
        # A new game per batch, because Ness can carry only so much.
        for start in range(0, len(shops), 12):
            batch = shops[start : start + 12]
            steps = ["flag 11 1"]
            for shop, kind, address, menu in batch:
                row = pick_row(rows[menu[0]], items)
                steps += [f"mark shop{shop}", f"money {MONEY}", "digest", f"say {address:06X}"] + PICK
                if kind == "BuySell":
                    steps += ["press A", "wait 40"] + PICK
                steps += ["text"] + ["press DOWN", "wait 12"] * row + ["press A", "wait 40"] + PICK
                steps += ["press A", "wait 40", "until idle 3000 B|-", "wait 20", "digest", "state finished"]
            save.write_bytes(bytes(32768))
            trace = run(folder, f"shops-{start + 1}", steps)
            parts = re.split(r"^MARK .*?shop(\d+).*$", trace, flags=re.M)
            assert [int(shop) for shop in parts[1::2]] == [shop[0] for shop in batch]
            for (shop, _, _, menu), part in zip(batch, parts[2::2], strict=True):
                stock = rows[menu[0]]
                row = pick_row(stock, items)
                listed = re.findall(r"\[(.*?)\]", re.search(r"^MENU w12\| (.*)$", part, re.M)[1])
                assert listed == [items[item]["Name"] for item in stock], (shop, listed)
                price = int(re.findall(r"^WIN w12.*?\$(\d+)", part, re.M)[row])
                assert re.search(rf"STATE finished .*idle=yes .*money={MONEY - price} ", part), (shop, price)
                before, after = (Counter(bytes.fromhex(bag)) for bag in re.findall(r"items=1:([0-9a-f]+)", part))
                bought = after - before
                assert bought == Counter([stock[row]]), (shop, bought)
            print(f"shops {batch[0][0]}-{batch[-1][0]} passed")
    finally:
        if original is not None:
            save.write_bytes(original)
        else:
            save.unlink(missing_ok=True)
    print(f"Redux shops: {len(shops)} vendors list and sell the upstream stock")


if __name__ == "__main__":
    main()
