"""Draw remaining settlement items in the PDA icon layer."""

from pda_bundle import abc, abx, BIAS, insert, jump


POOL_SIZE = 128
POOL = b"completion_dots"
METHOD = b"GetMapPointV2"
RED = b"destructible_tint"
PURPLE = b"sam_tint"
GREEN = b"faction_tint"
YELLOW = b"objective_tint"
ORANGE = b"limbo_tint"
OBJECTIVE = 4
KINDS = 6
OBJECTIVE_SCALE = 2.4


def loop(register, body):
    # Lua 5.0 increments the control register before testing the upper bound.
    return [jump(len(body)), *body, abx("FORLOOP", register, BIAS - len(body) - 1)]


def setup(code, keys):
    if code[687] & 63 != abc("FORLOOP", 0):
        raise ValueError("Stock PDA mesh pool changed")
    load = keys.load
    clone = [
        load(20, b"clone"), abc("SELF", 18, 12, 20),
        abc("LOADBOOL", 20, 0), abc("MOVE", 21, 13), abc("MOVE", 22, 0),
        abc("CALL", 18, 5, 2),
        abc("SETTABLE", 14, 15, 18),
        load(19, b"active"), abc("LOADBOOL", 20, 0), abc("SETTABLE", 18, 19, 20),
        load(19, b"material"), abc("GETTABLE", 19, 18, 19),
        load(20, b"pda_icons_dif"), abc("GETTABLE", 19, 19, 20),
        # Atlas slot 8 is the stock glowing dot.
        load(20, b"positionU"), load(21, 0), abc("SETTABLE", 19, 20, 21),
        load(20, b"positionV"), load(21, 6), abc("SETTABLE", 19, 20, 21),
    ]

    def tint(name):
        return [
            load(19, b"material"), abc("GETTABLE", 19, 18, 19),
            load(20, b"diffuse"), load(21, name), abc("GETTABLE", 21, 2, 21),
            abc("SETTABLE", 19, 20, 21),
        ]

    def color(name, r, g, b):
        return [
            keys.global_(15, b"Color"), load(17, b"new"), abc("SELF", 15, 15, 17),
            load(17, r), load(18, g), load(19, b), abc("CALL", 15, 5, 2),
            load(16, name), abc("SETTABLE", 2, 16, 15),
        ]

    pool = [
        *color(RED, 255, 0, 0), *color(PURPLE, 192, 48, 255), *color(GREEN, 16, 255, 64),
        *color(YELLOW, 255, 200, 0), *color(ORANGE, 255, 140, 0),
        abc("NEWTABLE", 14), load(15, POOL), abc("SETTABLE", 2, 15, 14),
        load(15, 0), load(16, POOL_SIZE), load(17, 1),
        *loop(15, clone + tint(RED)),
        load(15, POOL_SIZE), load(16, POOL_SIZE * 2), load(17, 1),
        *loop(15, clone + tint(GREEN)),
        load(15, POOL_SIZE * 2), load(16, POOL_SIZE * 3), load(17, 1),
        *loop(15, clone + tint(PURPLE)),
        load(15, POOL_SIZE * 3), load(16, POOL_SIZE * 4), load(17, 1),
        *loop(15, clone),
        load(15, POOL_SIZE * 4), load(16, POOL_SIZE * 5), load(17, 1),
        *loop(15, clone + tint(YELLOW)),
        load(15, POOL_SIZE * 5), load(16, POOL_SIZE * KINDS), load(17, 1),
        *loop(15, clone + tint(ORANGE)),
    ]
    return insert(code, 690, pool)


def update(code, keys, scale=()):
    if code[2021] & 63 != abc("LOADK", 0):
        raise ValueError("Stock PDA icon loop changed")
    load = keys.load
    # R14/15 are the map camera coordinates, R18 is zoom and R21 settlement opacity.
    # R25 is the settlement dot opacity. The plugin returns only objectives once it reaches zero.
    count = [
        abc("MOVE", 26, 23), abc("MOVE", 27, 22), load(28, 0),
        abc("MOVE", 29, 14), abc("MOVE", 30, 15), abc("MOVE", 31, 18),
        abc("MOVE", 32, 19), abc("MOVE", 33, 20), abc("MOVE", 34, 25), abc("CALL", 26, 9, 2),
    ]
    # Objectives keep full opacity at every zoom level.
    objective = [load(37, OBJECTIVE), abc("EQ", 0, 34, 37), jump(2), load(37, 100), abc("MUL", 36, 33, 37)]
    # Brighten green pickups during the crossfade without moving either endpoint.
    brighten = [
        load(37, 99), abc("SUB", 37, 37, 36), load(38, 0.4 / 99),
        abc("MUL", 37, 37, 38), abc("MUL", 37, 37, 36), abc("ADD", 36, 36, 37),
    ]
    draw = [
        abc("MOVE", 31, 23), abc("MOVE", 32, 22), abc("MOVE", 33, 27),
        abc("CALL", 31, 3, 5),
        abc("MUL", 35, 34, 28), abc("ADD", 35, 35, 27), abc("GETTABLE", 30, 24, 35),
        load(35, b"active"), abc("LOADBOOL", 36, 1), abc("SETTABLE", 30, 35, 36),
        load(35, b"opacity"), abc("MUL", 36, 25, 33), *objective,
        load(37, 1), abc("EQ", 0, 34, 37), jump(len(brighten)), *brighten,
        abc("SETTABLE", 30, 35, 36),
        load(35, b"position"), abc("GETTABLE", 35, 30, 35),
        load(37, b"set"), abc("SELF", 35, 35, 37),
        abc("MOVE", 37, 31), abc("MOVE", 38, 32), load(39, -54), abc("CALL", 35, 5, 1),
        load(35, b"scale"), abc("GETTABLE", 35, 30, 35),
        load(37, b"set"), abc("SELF", 35, 35, 37),
        load(37, 1.7), load(38, 1), abc("EQ", 0, 34, 38), jump(1), load(37, 1.35),
        load(38, OBJECTIVE), abc("EQ", 0, 34, 38), jump(1), load(37, OBJECTIVE_SCALE),
        *scale, abc("MOVE", 38, 37), load(39, 1), abc("CALL", 35, 5, 1),
    ]
    body = [
        load(31, b"active"), abc("LOADBOOL", 32, 0),
        abc("GETTABLE", 30, 24, 27), abc("SETTABLE", 30, 31, 32),
        abc("ADD", 30, 27, 28), abc("GETTABLE", 30, 24, 30), abc("SETTABLE", 30, 31, 32),
        load(30, POOL_SIZE * 2), abc("ADD", 30, 27, 30),
        abc("GETTABLE", 30, 24, 30), abc("SETTABLE", 30, 31, 32),
        load(30, POOL_SIZE * 3), abc("ADD", 30, 27, 30),
        abc("GETTABLE", 30, 24, 30), abc("SETTABLE", 30, 31, 32),
        load(30, POOL_SIZE * 4), abc("ADD", 30, 27, 30),
        abc("GETTABLE", 30, 24, 30), abc("SETTABLE", 30, 31, 32),
        load(30, POOL_SIZE * 5), abc("ADD", 30, 27, 30),
        abc("GETTABLE", 30, 24, 30), abc("SETTABLE", 30, 31, 32),
        abc("LE", 0, 27, 26), jump(len(draw)), *draw,
    ]
    refresh = [
        load(24, POOL), abc("GETTABLE", 24, 2, 24),
        load(25, 99), abc("SUB", 25, 25, 21),
        load(26, 0), abc("EQ", 1, 6, 26), jump(3),
        load(27, 11), abc("EQ", 0, 6, 27), jump(len(count)),
        *count,
        load(27, 0), load(28, POOL_SIZE), load(29, 1),
        *loop(27, body),
    ]
    return insert(code, 2021, [
        keys.global_(22, b"Game"), load(23, METHOD), abc("GETTABLE", 23, 22, 23),
        load(24, None), abc("EQ", 1, 23, 24), jump(len(refresh)),
        *refresh,
    ])
