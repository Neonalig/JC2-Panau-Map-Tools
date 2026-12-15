"""Build the Panau Map Tools PDA bundle."""

import argparse
from configparser import ConfigParser
from pathlib import Path
from pda_bundle import abc, abx, insert, jump, patch_bundle, patch_script, read_pda


STOCK_MOUSE = "d0e68f2189b98bcd74f1c54452020e9d3a3eb9a5d5ae6fd576fc12a4e6db4958"
STOCK_MAP = "e0df4e33a78c4d22070f1b7b70983640a5dd13d2e8f835315de635c8b93d4e03"


class Constants:
    def __init__(self, proto):
        self.original = proto.constants
        self.additions = []

    def index(self, value):
        if value in self.original:
            return self.original.index(value)
        if value not in self.additions:
            self.additions.append(value)
        return len(self.original) + self.additions.index(value)

    def global_(self, register, name):
        return abx("GETGLOBAL", register, self.index(name))

    def load(self, register, value):
        return abx("LOADK", register, self.index(value))


def mouse_controls(root):
    proto = root.children[4]
    if proto.code[314] != abc("EQ", 0, 18, 250 + proto.constants.index(0.0)):
        raise ValueError("Stock mouse controls changed")
    # Extraction uses the same map coordinates and empty-space drag as the PDA.
    extra = [abc("EQ", 1, 18, 250 + proto.constants.index(11.0)), jump(2)]
    return [(proto, [], insert(proto.code, 314, extra), 32)]


def edge_pan(keys):
    code = []
    exit_jumps = []

    def skip_when(name):
        code.extend((keys.global_(18, name), abc("LOADBOOL", 19, 1), abc("EQ", 1, 18, 19)))
        exit_jumps.append(len(code))
        code.append(0)

    for name in (b"g_pc_gamepad", b"g_grab_map", b"g_grab_zoom_map"):
        skip_when(name)

    code += [
        keys.global_(18, b"Game"),
        keys.load(19, b"GetCursorPos"),
        abc("SELF", 18, 18, 19),
        keys.load(20, 90.0),
        keys.load(21, 1.0),
        abc("CALL", 18, 4, 3),
        keys.global_(20, b"Game"),
        keys.load(21, b"GetCurrentDisplayResolution"),
        abc("SELF", 20, 20, 21),
        abc("CALL", 20, 2, 2),
        keys.global_(21, b"Game"),
        keys.load(22, b"GetDisplayResolution"),
        abc("SELF", 21, 21, 22),
        abc("MOVE", 23, 20),
        abc("CALL", 21, 3, 3),
        keys.load(20, None),
        abc("EQ", 1, 21, 20), jump(0),
        abc("EQ", 1, 22, 20), jump(0),
        keys.load(20, 0.0),
        abc("LE", 1, 21, 20), jump(0),
        abc("LE", 1, 22, 20), jump(0),
        abc("DIV", 20, 22, 21),
        abc("MUL", 18, 18, 20),
        keys.load(20, 0.94),
        keys.load(21, -0.94),
        abc("LT", 0, 20, 18), jump(1), keys.load(14, 0.9),
        abc("LT", 0, 18, 21), jump(1), keys.load(14, -0.9),
        abc("LT", 0, 20, 19), jump(1), keys.load(15, -0.9),
        abc("LT", 0, 19, 21), jump(1), keys.load(15, 0.9),
    ]
    for pc, word in enumerate(code):
        if pc in exit_jumps or word == jump(0):
            code[pc] = jump(len(code) - pc - 1)
    return code


def map_controls(root, settings):
    setup, update = root.children[1], root.children[4]
    changes = []
    keys = Constants(update)
    code = update.code.copy()

    if settings["EdgePan"]:
        code = insert(code, 584, edge_pan(keys), enter=True)
    if settings["InvertWheel"]:
        invert = [
            keys.global_(18, b"g_pc_gamepad"),
            abc("LOADBOOL", 19, 0),
            abc("EQ", 0, 18, 19),
            jump(1),
            abc("UNM", 17, 17),
        ]
        code = insert(code, 498, invert)
    if code != update.code:
        changes.append((update, keys.additions, code, 54))

    if settings["CloserZoom"]:
        keys = Constants(setup)
        code = setup.code.copy()
        if code[45] != abc("SETTABLE", 1, 250 + keys.index(b"zoom_in_max"), 250 + keys.index(-6000.0)):
            raise ValueError("Stock map zoom limit changed")
        code[45] = abc("SETTABLE", 1, 250 + keys.index(b"zoom_in_max"), 3)
        code = insert(code, 45, [keys.load(3, -3400.0)])
        changes.append((setup, keys.additions, code, 39))
    return changes


def build(game, source, settings):
    def edit(data):
        data = patch_script(data, STOCK_MOUSE, mouse_controls)
        return patch_script(data, STOCK_MAP, lambda root: map_controls(root, settings))

    return patch_bundle(source.read_bytes() if source else read_pda(game), edit)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Steam Just Cause 2 directory")
    parser.add_argument("output", type=Path, help="New pda.blz path")
    parser.add_argument("--ini", type=Path, default=Path(__file__).with_name("PanauMapTools.ini"))
    parser.add_argument("--source", type=Path, help="Existing PDA bundle to compose")
    args = parser.parse_args()
    if args.output.name.lower() != "pda.blz":
        parser.error("name the output pda.blz")
    ini = ConfigParser()
    with args.ini.open(encoding="utf-8-sig") as config:
        ini.read_file(config)
    settings = {name: ini.getboolean("Map", name, fallback=default)
                for name, default in (("EdgePan", True), ("InvertWheel", False), ("CloserZoom", False))}
    data = build(args.game, args.source, settings)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("xb") as output:
        output.write(data)


if __name__ == "__main__":
    main()
