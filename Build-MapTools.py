"""Build the Panau Map Tools PDA bundle."""

import argparse
from configparser import ConfigParser
from pathlib import Path
from pda_bundle import abc, abx, insert, jump, patch_bundle, patch_script, read_pda


STOCK_MOUSE = "d0e68f2189b98bcd74f1c54452020e9d3a3eb9a5d5ae6fd576fc12a4e6db4958"
STOCK_MAP = "e0df4e33a78c4d22070f1b7b70983640a5dd13d2e8f835315de635c8b93d4e03"
CLOSE_Z = -3400.0
STOCK_CLOSE_Z = -6000.0
DEFAULTS = {"EdgePan": True, "InvertWheel": True, "CloserZoom": True, "FogOfWar": True,
            "FrameRateFix": True}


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
        # SELF writes the receiver into A+1. Keep the method key outside both outputs.
        keys.global_(18, b"Game"),
        keys.load(20, b"GetCursorPos"),
        abc("SELF", 18, 18, 20),
        keys.load(20, 90.0),
        keys.load(21, 1.0),
        abc("CALL", 18, 4, 3),
        keys.load(20, None),
        abc("EQ", 1, 18, 20), jump(0),
        abc("EQ", 1, 19, 20), jump(0),
        keys.global_(20, b"Game"),
        keys.load(22, b"GetCurrentDisplayResolution"),
        abc("SELF", 20, 20, 22),
        abc("CALL", 20, 2, 2),
        keys.load(21, None),
        abc("EQ", 1, 20, 21), jump(0),
        keys.global_(21, b"Game"),
        keys.load(23, b"GetDisplayResolution"),
        abc("SELF", 21, 21, 23),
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


def smoothstep(keys, value, scratch):
    def rk(number):
        return 250 + keys.original.index(number)

    return [
        abc("LT", 0, value, rk(0.0)), jump(1), keys.load(value, 0.0),
        abc("LT", 0, rk(1.0), value), jump(1), keys.load(value, 1.0),
        abc("MUL", scratch, value, rk(2.0)),
        abc("SUB", scratch, rk(3.0), scratch),
        abc("MUL", value, value, value),
        abc("MUL", value, value, scratch),
    ]


def location_opacity(keys):
    from completion_dots import METHOD

    # Only the stock location branch reaches this code. Match against this frame's drawn dots.
    load = keys.load
    lookup = [
        load(28, -1), load(29, b"icon_coord_x"), load(30, b"icon_coord_y"),
        abc("GETTABLE", 29, 1, 29), abc("GETTABLE", 29, 29, 22),
        abc("GETTABLE", 30, 1, 30), abc("GETTABLE", 30, 30, 22),
        abc("CALL", 26, 5, 2),
        load(27, 99), abc("SUB", 27, 27, 21),
        abc("MUL", 26, 26, 27), abc("SUB", 25, 25, 26),
    ]
    query = [
        keys.global_(27, b"Game"), load(26, METHOD), abc("GETTABLE", 26, 27, 26),
        load(28, None), abc("EQ", 1, 26, 28), jump(len(lookup)),
        *lookup,
    ]
    return [
        load(25, 99), abc("EQ", 1, 21, 25), jump(len(query)),
        *query,
        load(26, b"icon"), abc("GETTABLE", 26, 2, 26), abc("GETTABLE", 26, 26, 22),
        load(27, b"opacity"), abc("SETTABLE", 26, 27, 25),
    ]


def settlement_fade(code, keys, closer):
    near = CLOSE_Z if closer else STOCK_CLOSE_Z
    start = STOCK_CLOSE_Z if closer else near - 0.2 * (near + 39800.0)
    # R21 is free between the clouds update and the end of the icon loop.
    opacity = [
        keys.load(21, near),
        abc("SUB", 21, 21, 18),
        keys.load(22, near - start),
        abc("DIV", 21, 21, 22),
        *smoothstep(keys, 21, 22),
        abc("MUL", 21, 21, 250 + keys.index(99.0)),
    ]
    # The stock settlement branch covers legend IDs 5 to 13. Dot markers use ID 14.
    if code[2117] != abc("LT", 0, 25, 250 + keys.index(14.0)):
        raise ValueError("Stock settlement filter changed")
    code = insert(code, 2130, location_opacity(keys), enter=True)
    # Refresh the visible targets before scoring their location icons.
    import completion_dots
    code = completion_dots.update(code, keys)
    return insert(code, 2021, opacity)


def frame_delta(keys):
    # Replace only the map update's local copy of pda_time_diff.
    return [
        keys.global_(5, b"Game"), keys.load(4, b"GetMapDelta"),
        abc("GETTABLE", 4, 5, 4), keys.load(6, None),
        abc("EQ", 1, 4, 6), jump(2),
        abc("CALL", 4, 2, 2), abc("MOVE", 3, 4),
    ]


def mouse_zoom(keys, settings):
    # Wheel ticks and cursor displacement already represent a distance. Held inputs use elapsed time.
    mouse = []
    if settings["FrameRateFix"]:
        mouse.extend([keys.load(24, 1 / 60), abc("MUL", 23, 17, 24)])
    if settings["InvertWheel"]:
        mouse.extend([
            keys.global_(24, b"g_grab_zoom_map"), abc("LOADBOOL", 25, 1),
            abc("EQ", 1, 24, 25), jump(1), abc("UNM", 23, 23),
        ])
    if not mouse:
        return []
    return [
        keys.global_(24, b"g_pc_gamepad"), abc("LOADBOOL", 25, 1),
        abc("EQ", 1, 24, 25), jump(len(mouse)), *mouse,
    ]


def map_controls(root, settings):
    import completion_dots

    setup, update = root.children[1], root.children[4]
    changes = []
    keys = Constants(update)
    code = update.code.copy()
    closer = settings["CloserZoom"] or settings["FogOfWar"]
    code = settlement_fade(code, keys, closer)
    if closer:
        # The update compares the proposed camera Z, then reloads the limit on overshoot.
        for pc, register in ((635, 23), (638, 22)):
            if code[pc] != abc("GETTABLE", register, 1, 250 + keys.index(b"zoom_in_max")):
                raise ValueError("Stock map zoom clamp changed")
            code[pc] = keys.load(register, CLOSE_Z)

    if code[632] != abc("MUL", 23, 17, 3):
        raise ValueError("Stock zoom timing changed")
    code = insert(code, 633, mouse_zoom(keys, settings))
    if settings["EdgePan"]:
        code = insert(code, 584, edge_pan(keys), enter=True)
    if settings["FrameRateFix"]:
        if code[2] != keys.global_(3, b"pda_time_diff"):
            raise ValueError("Stock PDA timing changed")
        code = insert(code, 3, frame_delta(keys))
    changes.append((update, keys.additions, code, 54))

    keys = Constants(setup)
    code = completion_dots.setup(setup.code.copy(), keys)
    if closer:
        if code[45] != abc("SETTABLE", 1, 250 + keys.index(b"zoom_in_max"), 250 + keys.index(STOCK_CLOSE_Z)):
            raise ValueError("Stock map zoom limit changed")
        code[45] = abc("SETTABLE", 1, 250 + keys.index(b"zoom_in_max"), 3)
        code = insert(code, 45, [keys.load(3, CLOSE_Z)])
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
    settings = {}
    for name, default in DEFAULTS.items():
        settings[name] = ini.getboolean("Map", name, fallback=default)
    data = build(args.game, args.source, settings)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("xb") as output:
        output.write(data)


if __name__ == "__main__":
    main()
