"""Build the Panau Map Tools PDA bundle."""

import argparse
from configparser import ConfigParser
from pathlib import Path
from pda_bundle import abc, abx, insert, jump, patch_bundle, patch_script, read_pda
import fast_travel


STOCK_MOUSE = "d0e68f2189b98bcd74f1c54452020e9d3a3eb9a5d5ae6fd576fc12a4e6db4958"
STOCK_ICON_MOUSE = "a931412e383d157036b2a180f81c90ac8efc7de76d70d3a06da01030a42988af"
STOCK_MAP = "e0df4e33a78c4d22070f1b7b70983640a5dd13d2e8f835315de635c8b93d4e03"
CLOSE_Z = -2000.0
STOCK_CLOSE_Z = -6000.0
MIN_SCREEN_SCALE = 0.70
DEFAULTS = {"EdgePan": True, "InvertWheel": True, "CloserZoom": True, "FogOfWar": True,
            "FrameRateFix": True, "CursorZoom": True, "DragOverIcons": True}
SHRINK_MODES = (1, 0, 2)
DEFAULT_SHRINK_MODE = 2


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


def icon_mouse(root, drag):
    # The cursor script already pans underneath icons. Defer the separate
    # icon delegate until release, tracking movement even off the hit box.
    proto = root.children[9]
    keys = Constants(proto)
    code = proto.code.copy()
    if code[129] != keys.load(18, 1) or code[179] != keys.global_(24, b"UI_CLICK_LEFT_DOWN"):
        raise ValueError("Stock icon mouse dispatch changed")
    if drag:
        code[129] = keys.load(18, 2)
        code = insert(code, 122, icon_click(keys), enter=True)
    if code[88] != abc("MOVE", 15, 21) or code[89] != abc("MOVE", 7, 19):
        raise ValueError("Stock icon hit selection changed")
    code = insert(code, 88, rank_icon_hit(keys))
    code = insert(code, 44, hover_mode(keys))
    return [(proto, keys.additions, code, 28)]


def hover_mode(keys):
    load = keys.load
    return [
        abx("SETGLOBAL", 8, keys.index(b"g_pc_precise_hover")),
        keys.global_(16, b"g_pc_gamepad"), abc("LOADBOOL", 17, 1),
        abc("EQ", 1, 16, 17), jump(13),
        keys.global_(16, b"Game"), load(17, b"GetMapPointV2"), abc("GETTABLE", 16, 16, 17),
        abc("EQ", 1, 16, 8), jump(8),
        abc("MOVE", 17, 14), load(18, -3), abc("CALL", 16, 3, 2),
        abx("SETGLOBAL", 16, keys.index(b"g_pc_precise_hover")),
        load(17, 1), abc("EQ", 0, 16, 17), jump(1), load(8, 4),
    ]


def rank_icon_hit(keys):
    def k(value):
        return 250 + keys.index(value)

    # R8 carries the best angular distance across the stock hit tests.
    code = [
        abc("EQ", 1, 8, k(None)), jump(0),
        keys.global_(21, b"Vector"), abc("SELF", 21, 21, k(b"new")), abc("CALL", 21, 2, 2),
        abc("SELF", 22, 21, k(b"setVector")), abc("GETTABLE", 24, 19, k(b"position")), abc("CALL", 22, 3, 1),
        abc("SELF", 22, 21, k(b"transform")), abc("MOVE", 24, 20), abc("CALL", 22, 3, 1),
        abc("SELF", 22, 21, k(b"subtract")), abc("MOVE", 24, 2), abc("CALL", 22, 3, 1),
        abc("SELF", 22, 21, k(b"normalize")), abc("CALL", 22, 2, 1),
        abc("SELF", 22, 21, k(b"subtract")), abc("MOVE", 24, 3), abc("CALL", 22, 3, 1),
        keys.load(22, 0),
    ]
    for axis in (b"x", b"y", b"z"):
        code += [abc("GETTABLE", 23, 21, k(axis)), abc("MUL", 23, 23, 23), abc("ADD", 22, 22, 23)]
    code += [abc("LT", 0, 22, 8), jump(2), abc("MOVE", 8, 22), abc("MOVE", 7, 19), jump(3)]
    code[1] = jump(len(code) - 2)
    return code


def snap_waypoint(proto):
    keys = Constants(proto)
    if proto.code[87] != abc("MOVE", 7, 9):
        raise ValueError("Stock waypoint placement changed")
    load = keys.load
    code = [
        keys.global_(10, b"Game"), load(11, b"GetMapPointV2"), abc("GETTABLE", 11, 10, 11),
        load(12, None), abc("EQ", 1, 11, 12), jump(13),
        abc("MOVE", 12, 10), load(13, -4), abc("MOVE", 14, 9), abc("MOVE", 15, 8),
        load(16, b"map_cam"), abc("GETTABLE", 16, 1, 16),
        load(17, b"position"), abc("GETTABLE", 16, 16, 17),
        load(17, b"z"), abc("GETTABLE", 16, 16, 17),
        abc("CALL", 11, 6, 3), abc("MOVE", 9, 11), abc("MOVE", 8, 12),
    ]
    return proto, keys.additions, insert(proto.code, 87, code), 18


def snap_gamepad_waypoint(proto):
    # The controller places the marker at the cursor box. Snap a copy so the box itself stays put.
    keys = Constants(proto)
    code = proto.code.copy()
    x, y = 250 + keys.index(b"coll_box_target_x"), 250 + keys.index(b"coll_box_target_y")
    reads = {26: (10, x), 27: (11, y), 48: (10, x), 49: (11, y)}
    if code[20] != abc("GETTABLE", 8, 1, 250 + keys.index(b"debug")) or any(
            code[pc] != abc("GETTABLE", register, 1, key) for pc, (register, key) in reads.items()):
        raise ValueError("Stock gamepad waypoint placement changed")
    # Registers above the stock frame do not survive the later GetWayPoint call. Keep the copy on the state table.
    snapped = {x: 250 + keys.index(b"snapped_waypoint_x"), y: 250 + keys.index(b"snapped_waypoint_y")}
    for pc, (register, key) in reads.items():
        code[pc] = abc("GETTABLE", register, 1, snapped[key])
    load = keys.load
    snap = [
        abc("GETTABLE", 13, 1, x), abc("GETTABLE", 14, 1, y),
        keys.global_(15, b"Game"), load(16, b"GetMapPointV2"), abc("GETTABLE", 16, 15, 16),
        load(17, None), abc("EQ", 1, 16, 17), jump(13),
        abc("MOVE", 17, 15), load(18, -4), abc("MOVE", 19, 13), abc("MOVE", 20, 14),
        load(21, b"map_cam"), abc("GETTABLE", 21, 2, 21),
        load(22, b"position"), abc("GETTABLE", 21, 21, 22),
        load(22, b"z"), abc("GETTABLE", 21, 21, 22),
        abc("CALL", 16, 6, 3), abc("MOVE", 13, 16), abc("MOVE", 14, 17),
        abc("SETTABLE", 1, snapped[x], 13), abc("SETTABLE", 1, snapped[y], 14),
    ]
    return proto, keys.additions, insert(code, 20, snap, enter=True), 23


def icon_click(keys):
    def k(value):
        return 250 + keys.index(value)

    # R7 is the current hit. Keep the press on the mouse script across frames.
    nil, one = k(None), k(1)
    pending, x, y = k(b"pressed_icon"), k(b"press_x"), k(b"press_y")
    click = [
        abc("SETTABLE", 0, pending, nil),
        abc("SELF", 21, 7, k(b"mouse_delegate")),
        keys.global_(23, b"UI_CLICK_LEFT_DOWN"), abc("CALL", 21, 3, 1),
    ]
    press = [
        abc("SETTABLE", 0, pending, 7), abc("SETTABLE", 0, x, 19),
        abc("SETTABLE", 0, y, 20), jump(0),
    ]
    code = [
        keys.global_(16, b"Game"), abc("SELF", 16, 16, k(b"GetMouseButton")),
        keys.load(18, 0), abc("CALL", 16, 3, 2),
        abc("GETTABLE", 17, 0, k(b"last_button_down")), abc("GETTABLE", 18, 17, one),
        abc("SETTABLE", 17, one, 16),
        abc("GETTABLE", 17, 0, pending), abc("SETTABLE", 0, pending, nil),
        abc("EQ", 1, 7, nil), jump(0),
        keys.global_(19, b"g_pc_gamepad"), abc("LOADBOOL", 20, 1),
        abc("EQ", 1, 19, 20), jump(0),
        keys.global_(19, b"Game"), abc("SELF", 19, 19, k(b"GetCursorPos")),
        keys.load(21, 90), keys.load(22, 1), abc("CALL", 19, 4, 3),
        abc("LOADBOOL", 21, 1), abc("EQ", 1, 18, 21), jump(len(press) + 2),
        abc("EQ", 0, 16, 21), jump(0), *press,
        abc("EQ", 0, 17, 7), jump(0),
        abc("GETTABLE", 22, 0, x), abc("SUB", 22, 22, 19), abc("MUL", 22, 22, 22),
        abc("GETTABLE", 23, 0, y), abc("SUB", 23, 23, 20), abc("MUL", 23, 23, 23),
        abc("ADD", 22, 22, 23), abc("LT", 1, k(0.008 ** 2), 22), jump(0),
        abc("SETTABLE", 0, pending, 7), abc("EQ", 1, 16, 21), jump(0), *click,
    ]
    return [jump(len(code) - pc - 1) if word == jump(0) else word for pc, word in enumerate(code)]


def edge_pan(keys, cursor_zoom):
    code = []
    exit_jumps = []

    def skip_when(name):
        code.extend((keys.global_(18, name), abc("LOADBOOL", 19, 1), abc("EQ", 1, 18, 19)))
        exit_jumps.append(len(code))
        code.append(0)

    for name in (b"g_pc_gamepad", b"g_grab_map", b"g_grab_zoom_map"):
        skip_when(name)

    if cursor_zoom:
        code += [keys.load(18, 0), abc("EQ", 0, 17, 18), jump(0)]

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


def scale_icon(keys, size, base=None):
    # Freeze the native size at the stock limit. Perspective magnifies the
    # mesh by STOCK_CLOSE_Z / Z, so compensate before shrinking on screen.
    a, b = size + 1, size + 2
    rate = (1 - MIN_SCREEN_SCALE) / (CLOSE_Z - STOCK_CLOSE_Z)
    body = [
        abc("SUB", a, 18, a), keys.load(b, rate), abc("MUL", a, a, b),
        keys.load(b, 1), abc("SUB", a, b, a),
        keys.load(b, 1 / STOCK_CLOSE_Z), abc("MUL", b, 18, b),
        abc("MUL", a, a, b),
        keys.load(b, MIN_SCREEN_SCALE * CLOSE_Z / STOCK_CLOSE_Z),
        abc("LT", 0, a, b), jump(1), abc("MOVE", a, b),
    ]
    if base is not None:
        body.append(keys.load(size, base))
    body.append(abc("MUL", size, size, a))
    return [keys.load(a, STOCK_CLOSE_Z), abc("LT", 0, a, 18), jump(len(body)), *body]


def arrow_trace(keys):
    from completion_dots import METHOD

    load = keys.load
    trace = [
        load(30, -2), abc("MOVE", 31, 18), abc("MOVE", 32, 27),
        load(33, b"rico"), abc("GETTABLE", 33, 2, 33),
        load(34, b"scale"), abc("GETTABLE", 33, 33, 34),
        load(34, b"x"), abc("GETTABLE", 33, 33, 34), abc("CALL", 28, 6, 1),
    ]
    return [
        keys.global_(29, b"Game"), load(28, METHOD), abc("GETTABLE", 28, 29, 28),
        load(30, None), abc("EQ", 1, 28, 30), jump(len(trace)), *trace,
    ]


def fixed_icons(code, keys, scale):
    # Stock skips slot zero via icon_zoomscale[0] == nil. Only 1..no_icons have meshes.
    if code[2021] != keys.load(22, 0):
        raise ValueError("Stock icon loop start changed")
    code[2021] = keys.load(22, 1)
    if code[2029] != abc("EQ", 0, 25, 26) or code[2030] & 63 != abc("JMP", 0):
        raise ValueError("Stock fixed icon branch changed")
    fixed = [
        keys.global_(25, b"type"), keys.load(26, 13), keys.load(27, 4),
        abc("EQ", 0, 25, 26), jump(1), keys.load(27, 2.2),
        *scale,
        keys.load(25, b"icon"), abc("GETTABLE", 25, 2, 25), abc("GETTABLE", 25, 25, 22),
        keys.load(26, b"scale"), abc("GETTABLE", 25, 25, 26),
        keys.load(28, b"set"), abc("SELF", 25, 25, 28),
        abc("MOVE", 28, 27), keys.load(29, 1), abc("CALL", 25, 5, 1),
    ]
    code[2029] = abc("EQ", 1, 25, 26)
    return insert(code, 2030, [jump(len(fixed) + 1), *fixed])


def settlement_fade(code, keys, closer, shrink):
    near = CLOSE_Z if closer else STOCK_CLOSE_Z
    start = STOCK_CLOSE_Z if closer else near - 0.2 * (near + 39800.0)
    if not closer:
        shrink = 0

    if shrink:
        if code[2427] != keys.load(28, b"rico") or code[2431] != abc("MOVE", 30, 27):
            raise ValueError("Stock player arrow scale changed")
        code = insert(code, 2435, arrow_trace(keys))
        code = insert(code, 2427, scale_icon(keys, 27, 4.5 * (1 - STOCK_CLOSE_Z * 0.0002)))
    if shrink == 2:
        # Scale before the mission animation and menu multipliers.
        if code[2267] >> 24 != 24 or code[2004] >> 24 != 20:
            raise ValueError("Stock map icon scale changed")
        code = insert(code, 2267, scale_icon(keys, 23, 22 - STOCK_CLOSE_Z * 0.00024))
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
    if shrink == 2:
        code = fixed_icons(code, keys, scale_icon(keys, 27))
    import completion_dots
    code = completion_dots.update(code, keys, scale_icon(keys, 37) if shrink == 2 else ())
    code = insert(code, 2021, opacity)
    if shrink == 2:
        code = insert(code, 2004, scale_icon(keys, 19, 4 - STOCK_CLOSE_Z * 0.00024))
    return code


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


def cursor_zoom(keys):
    # R23/R24 include the native aspect correction. The stock drag hit test adds
    # cursor * 64 * (-Z) / 39800 to the map center. Cancel only the change in that offset.
    code = [keys.load(28, 0), abc("EQ", 1, 17, 28), jump(0), abc("LOADBOOL", 29, 1)]
    for name in (b"g_pc_gamepad", b"g_grab_map", b"g_grab_zoom_map"):
        code += [keys.global_(28, name), abc("EQ", 1, 28, 29), jump(0)]
    code += [
        keys.load(28, b"map_cam"), abc("GETTABLE", 28, 2, 28),
        keys.load(29, b"position"), abc("GETTABLE", 28, 28, 29),
        keys.load(29, b"z"), abc("GETTABLE", 28, 28, 29),
        abc("EQ", 1, 22, 28), jump(0),
        abc("SUB", 28, 22, 28),
        keys.load(29, 64 / 39800), abc("MUL", 28, 28, 29),
        keys.load(30, -16384), keys.load(31, 16384),
    ]
    # Clamp before old_tests_x/y are recorded so a follow-up drag starts at the visible point.
    for center, cursor, name in ((4, 23, b"marker_world_pos_x"), (5, 24, b"marker_world_pos_y")):
        code += [
            abc("MUL", 29, cursor, 28), abc("ADD", center, center, 29),
            abc("LT", 0, center, 30), jump(1), abc("MOVE", center, 30),
            abc("LT", 0, 31, center), jump(1), abc("MOVE", center, 31),
            abx("SETGLOBAL", center, keys.index(name)),
        ]
    return [jump(len(code) - pc - 1) if word == jump(0) else word for pc, word in enumerate(code)]


def hide_stock_faction_icons(proto):
    keys = Constants(proto)
    if proto.code[331] != abc("GETTABLE", 29, 1, 250 + keys.index(b"icon_type")):
        raise ValueError("Stock PDA icon table changed")
    code = [keys.load(36, 13), abc("EQ", 0, 20, 36), jump(1), keys.load(20, 0)]
    return proto, keys.additions, insert(proto.code, 331, code), 38


def map_controls(root, settings):
    import completion_dots

    setup, update = root.children[1], root.children[4]
    changes = []
    keys = Constants(update)
    code = update.code.copy()
    closer = settings["CloserZoom"] or settings["FogOfWar"]
    code = settlement_fade(code, keys, closer, settings["ShrinkIcons"])
    if code[803] != jump(29):
        raise ValueError("Stock overlapping icon scan changed")
    code = insert(code, 803, [
        keys.global_(39, b"g_pc_precise_hover"), keys.load(40, 1),
        abc("EQ", 1, 39, 40), jump(84),
    ])
    if closer:
        # The update compares the proposed camera Z, then reloads the limit on overshoot.
        for pc, register in ((635, 23), (638, 22)):
            if code[pc] != abc("GETTABLE", register, 1, 250 + keys.index(b"zoom_in_max")):
                raise ValueError("Stock map zoom clamp changed")
            code[pc] = keys.load(register, CLOSE_Z)

    if settings["CursorZoom"]:
        if code[684] != abc("DIV", 28, 23, 250 + keys.index(0.015625)):
            raise ValueError("Stock map cursor projection changed")
        code = insert(code, 684, cursor_zoom(keys), enter=True)
    if code[632] != abc("MUL", 23, 17, 3):
        raise ValueError("Stock zoom timing changed")
    code = insert(code, 633, mouse_zoom(keys, settings))
    if settings["EdgePan"]:
        code = insert(code, 584, edge_pan(keys, settings["CursorZoom"]), enter=True)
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
    return changes + [snap_gamepad_waypoint(root.children[19]), snap_waypoint(root.children[20]),
                      hide_stock_faction_icons(root.children[5])]


def build(game, source, settings):
    def edit(data):
        data = patch_script(data, STOCK_MOUSE, mouse_controls)
        data = patch_script(data, STOCK_ICON_MOUSE, lambda root: icon_mouse(root, settings["DragOverIcons"]))
        data = patch_script(data, fast_travel.STOCK_DETAILS, lambda root: fast_travel.patch(root, Constants))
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
    mode = ini.getint("Map", "ShrinkIcons", fallback=DEFAULT_SHRINK_MODE)
    settings["ShrinkIcons"] = mode if mode in SHRINK_MODES else DEFAULT_SHRINK_MODE
    data = build(args.game, args.source, settings)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("xb") as output:
        output.write(data)


if __name__ == "__main__":
    main()
