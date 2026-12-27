"""Report the stock HUD's heat alarm cover to the radar overlay."""

import json
from pathlib import Path
import sys
import tempfile

import marker_atlas
from pda_bundle import abc, abx, insert, jump, patch_bundle, patch_script, read_pc4

MAIN_MENU = 0x481771EE
MINIMAP = "e4188bb97b8ff8bfadfff1306322825e01495ef4040f8cf62a596742e923471c"
MOD = "jc2.panau-map-tools.radar"


def edit(root):
    update = root.children[3]
    end = len(update.code) - 1
    if end != 555 or update.code[end] != abc("RETURN", 0, 1):
        raise ValueError("Unknown minimap update")
    additions = [b"LuaGame", b"Game", b"MapRadarCover", None]

    def index(key):
        if key in update.constants:
            return update.constants.index(key)
        return len(update.constants) + additions.index(key)

    def rk(key):
        return 250 + index(key)

    # The black circle outlasts the alarm text. Read it after all fade paths converge.
    # Methods live on LuaGame. Game is the instance created by the HUD.
    code = [
        abx("GETGLOBAL", 3, index(b"LuaGame")), abc("EQ", 1, 3, rk(None)), jump(15),
        abc("GETTABLE", 3, 3, rk(b"MapRadarCover")), abc("EQ", 1, 3, rk(None)), jump(12),
        abx("GETGLOBAL", 4, index(b"Game")), abc("EQ", 1, 4, rk(None)), jump(9),
        abc("GETTABLE", 5, 2, rk(b"black_circle")), abc("GETTABLE", 5, 5, rk(b"active")),
        abc("LOADBOOL", 6, 1), abc("EQ", 1, 5, 6), jump(2),
        abx("LOADK", 5, index(0)), jump(1), abx("LOADK", 5, index(1)),
        abc("CALL", 3, 3, 1),
    ]
    return [(update, additions, insert(update.code, end, code, enter=True), 7)]


def stage(game, output):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Asset Composition/tools"))
    from stage_blz import stage_blz

    stock = read_pc4(game, MAIN_MENU)
    with tempfile.TemporaryDirectory() as folder:
        bundle = Path(folder) / "main_menu.blz"
        bundle.write_bytes(patch_bundle(stock, lambda data: patch_script(data, MINIMAP, edit), b"main_menu.agui"))
        stage_blz(stock, bundle, output, MOD, patches=True)

    # The HUD loads pda_icons_dif before the PDA opens. Both copies need the same cells.
    operation, delta = marker_atlas.operation(game, stock)
    del operation["source_asset"]
    mods = output / "AssetComposition" / "mods"
    path = mods / (MOD + ".jc2mod.json")
    manifest = json.loads(path.read_bytes())
    manifest["contributions"][0]["operations"].append(operation)
    (mods / MOD / (operation["payload_sha256"] + ".bin")).write_bytes(delta)
    path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
