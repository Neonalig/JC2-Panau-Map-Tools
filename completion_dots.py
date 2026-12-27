"""Draw remaining settlement items in the PDA icon layer."""

from marker_atlas import BUBBLES, BUBBLE_SIZE, BUBBLE_Y, GLASS_SIZE, GLASS_Y, WIDTH
from pda_bundle import abc, abx, BIAS, insert, jump


INITIAL_MESHES = 768
POOL = b"completion_dots"
TEMPLATE = b"dot_template"
PARENT = b"dot_parent"
OWNER = b"dot_owner"
VISIBLE = b"dot_count"
SLOTS = b"bubble_slots"
METHOD = b"GetMapPointV2"
OBJECTIVE = 4
KINDS = 6
BUBBLE_PIXELS = 32
DOT_PIXELS = 12
PICKUP_PIXELS = 10
OBJECTIVE_PIXELS = 16
DEPTH = -54
# The stock icons.mesh quad spans -50 to 50. At Z=-39800 the map fills the screen vertically.
PIXEL_SCALE = 32768 / (39800 * 1080 * 100)


def loop(register, body):
    # Lua 5.0 increments the control register before testing the upper bound.
    return [jump(len(body)), *body, abx("FORLOOP", register, BIAS - len(body) - 1)]


def setup(code, keys):
    load = keys.load
    slots = []
    for index, slot in enumerate(BUBBLES):
        slots.extend([load(15, slot), load(16, index), abc("SETTABLE", 14, 15, 16)])
    return insert(code, 690, [
        # Build the common pool alongside the stock icons. Keep the clone arguments for overflow.
        load(15, TEMPLATE), abc("SETTABLE", 2, 15, 12),
        load(15, PARENT), abc("SETTABLE", 2, 15, 13),
        load(15, OWNER), abc("SETTABLE", 2, 15, 0),
        load(15, VISIBLE), load(16, 0), abc("SETTABLE", 2, 15, 16),
        abc("NEWTABLE", 14), load(15, POOL), abc("SETTABLE", 2, 15, 14),
        load(15, 0), load(16, INITIAL_MESHES), load(17, 1),
        *loop(15, [
            load(20, b"clone"), abc("SELF", 18, 12, 20),
            abc("LOADBOOL", 20, 0), abc("MOVE", 21, 13), abc("MOVE", 22, 0),
            abc("CALL", 18, 5, 2), abc("SETTABLE", 14, 15, 18),
            load(19, b"active"), abc("LOADBOOL", 20, 0), abc("SETTABLE", 18, 19, 20),
        ]),
        abc("NEWTABLE", 14), load(15, SLOTS), abc("SETTABLE", 2, 15, 14), *slots,
    ])


def update(code, keys, scale=()):
    load = keys.load
    # R14/15 are the map camera coordinates, R18 is zoom and R21 settlement opacity.
    count = [
        abc("MOVE", 26, 23), abc("MOVE", 27, 22), load(28, 0),
        abc("MOVE", 29, 14), abc("MOVE", 30, 15), abc("MOVE", 31, 18),
        abc("MOVE", 32, 19), abc("MOVE", 33, 20), abc("MOVE", 34, 25), abc("CALL", 26, 9, 2),
    ]
    clone = [
        load(38, TEMPLATE), abc("GETTABLE", 38, 2, 38),
        load(40, b"clone"), abc("SELF", 38, 38, 40),
        abc("LOADBOOL", 40, 0),
        load(41, PARENT), abc("GETTABLE", 41, 2, 41),
        load(42, OWNER), abc("GETTABLE", 42, 2, 42),
        abc("CALL", 38, 5, 2), abc("SETTABLE", 24, 30, 38),
    ]

    def paint(column, size, y, pixels, opacity):
        # R30 counts actual meshes. Only the transition needs two per point.
        return [
            abc("ADD", 30, 30, 29), abc("GETTABLE", 38, 24, 30), load(39, None),
            abc("EQ", 0, 38, 39), jump(len(clone)), *clone,
            load(39, b"active"), abc("LOADBOOL", 40, 1), abc("SETTABLE", 38, 39, 40),
            load(39, b"opacity"), *opacity, abc("SETTABLE", 38, 39, 40),
            load(39, b"material"), abc("GETTABLE", 39, 38, 39),
            load(40, b"pda_icons_dif"), abc("GETTABLE", 39, 39, 40),
            load(40, b"scaleU"), load(41, size / WIDTH), abc("SETTABLE", 39, 40, 41),
            load(40, b"scaleV"), abc("SETTABLE", 39, 40, 41),
            load(40, b"positionU"), abc("SETTABLE", 39, 40, column),
            load(40, b"positionV"), load(41, (WIDTH - y - size) / size), abc("SETTABLE", 39, 40, 41),
            load(39, b"position"), abc("GETTABLE", 39, 38, 39),
            load(41, b"set"), abc("SELF", 39, 39, 41),
            abc("MOVE", 41, 31), abc("MOVE", 42, 32), load(43, DEPTH), abc("CALL", 39, 5, 1),
            load(39, b"scale"), abc("GETTABLE", 39, 38, 39),
            load(41, b"set"), abc("SELF", 39, 39, 41),
            *pixels, abc("MOVE", 42, 41), load(43, 1), abc("CALL", 39, 5, 1),
        ]

    dot = paint(34, GLASS_SIZE, GLASS_Y, [
        load(41, DOT_PIXELS), load(42, 1), abc("EQ", 0, 34, 42), jump(1), load(41, PICKUP_PIXELS),
        load(42, OBJECTIVE), abc("EQ", 0, 34, 42), jump(1), load(41, OBJECTIVE_PIXELS),
        abc("MUL", 41, 41, 25),
    ], [abc("SUB", 40, 29, 36), abc("MUL", 40, 35, 40)])
    bubble = paint(33, BUBBLE_SIZE, BUBBLE_Y, [
        load(41, DEPTH), abc("SUB", 41, 41, 18), load(42, PIXEL_SCALE * BUBBLE_PIXELS), abc("MUL", 41, 41, 42),
    ], [abc("MUL", 40, 35, 36)])
    draw = [
        abc("MOVE", 31, 23), abc("MOVE", 32, 22), abc("MOVE", 33, 27),
        abc("CALL", 31, 3, 8),
        load(33, SLOTS), abc("GETTABLE", 33, 2, 33), abc("GETTABLE", 33, 33, 37),
        load(37, None), abc("EQ", 0, 33, 37), jump(1), load(36, 0),
        abc("LT", 0, 36, 29), jump(len(dot)), *dot,
        load(37, 0), abc("LT", 0, 37, 36), jump(len(bubble)), *bubble,
    ]
    hide = [
        abc("GETTABLE", 30, 24, 27),
        load(31, b"active"), abc("LOADBOOL", 32, 0), abc("SETTABLE", 30, 31, 32),
    ]
    shrink = []
    if scale:
        shrink = [
            load(37, -6000), abc("LT", 0, 37, 18), jump(len(scale) + 2),
            load(37, (6000 + DEPTH) * PIXEL_SCALE), *scale, abc("MOVE", 25, 37),
        ]
    trace = [
        abc("MOVE", 31, 23), abc("MOVE", 32, 22), load(33, -6), abc("MOVE", 34, 30),
        abc("GETTABLE", 35, 24, 29),
        load(36, b"opacity"), abc("GETTABLE", 36, 35, 36),
        load(37, b"scale"), abc("GETTABLE", 37, 35, 37),
        load(38, b"x"), abc("GETTABLE", 37, 37, 38),
        abc("MOVE", 35, 36), abc("MOVE", 36, 37), abc("CALL", 31, 6, 1),
    ]
    refresh = [
        load(24, POOL), abc("GETTABLE", 24, 2, 24),
        load(25, 99), abc("SUB", 25, 25, 21),
        load(26, 0), abc("EQ", 1, 6, 26), jump(3),
        load(27, 11), abc("EQ", 0, 6, 27), jump(len(count)),
        *count,
        load(25, DEPTH), abc("SUB", 25, 25, 18), load(27, PIXEL_SCALE), abc("MUL", 25, 25, 27), *shrink,
        load(27, 0), abc("MOVE", 28, 26), load(29, 1), load(30, 0),
        *loop(27, draw),
        load(31, 0), abc("LT", 0, 31, 30), jump(len(trace)), *trace,
        # Only retire the slots that disappeared since the previous frame.
        load(27, VISIBLE), abc("GETTABLE", 28, 2, 27), abc("SETTABLE", 2, 27, 30),
        abc("MOVE", 27, 30), load(29, 1), *loop(27, hide),
    ]
    return insert(code, 2021, [
        keys.global_(22, b"Game"), load(23, METHOD), abc("GETTABLE", 23, 22, 23),
        load(24, None), abc("EQ", 1, 23, 24), jump(len(refresh)),
        *refresh,
    ])
