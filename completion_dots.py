"""Draw remaining settlement items in the PDA icon layer."""

from pda_bundle import abc, abx, BIAS, insert, jump


POOL_SIZE = 128
POOL = b"completion_dots"
METHOD = b"GetMapPoint"
TINTS = b"completion_tints"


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
    # GetMapPoint returns 0 for destructibles and 1 for collectibles.
    tints = [abc("NEWTABLE", 14), load(15, TINTS), abc("SETTABLE", 2, 15, 14)]
    for resource, channel in enumerate((0, 255)):
        tints += [
            keys.global_(15, b"Color"), load(17, b"new"), abc("SELF", 15, 15, 17),
            load(17, 255), load(18, channel), load(19, channel), abc("CALL", 15, 5, 2),
            load(16, resource), abc("SETTABLE", 14, 16, 15),
        ]
    pool = [
        *tints,
        abc("NEWTABLE", 14), load(15, POOL), abc("SETTABLE", 2, 15, 14),
        load(15, 0), load(16, POOL_SIZE), load(17, 1),
        *loop(15, clone),
    ]
    return insert(code, 690, pool)


def update(code, keys):
    if code[2021] & 63 != abc("LOADK", 0):
        raise ValueError("Stock PDA icon loop changed")
    load = keys.load
    # R14/15 are the map camera coordinates, R18 is zoom and R21 settlement opacity.
    count = [
        abc("MOVE", 26, 23), abc("MOVE", 27, 22), load(28, 0),
        abc("MOVE", 29, 14), abc("MOVE", 30, 15), abc("MOVE", 31, 18),
        abc("CALL", 26, 6, 2),
    ]
    draw = [
        abc("MOVE", 31, 23), abc("MOVE", 32, 22), abc("MOVE", 33, 27),
        abc("CALL", 31, 3, 5),
        load(35, b"material"), abc("GETTABLE", 35, 30, 35),
        load(36, TINTS), abc("GETTABLE", 36, 2, 36), abc("GETTABLE", 36, 36, 34),
        load(37, b"diffuse"), abc("SETTABLE", 35, 37, 36),
        load(35, b"active"), abc("LOADBOOL", 36, 1), abc("SETTABLE", 30, 35, 36),
        load(35, b"opacity"), abc("MUL", 36, 25, 33), abc("SETTABLE", 30, 35, 36),
        load(35, b"position"), abc("GETTABLE", 35, 30, 35),
        load(37, b"set"), abc("SELF", 35, 35, 37),
        abc("MOVE", 37, 31), abc("MOVE", 38, 32), load(39, -54), abc("CALL", 35, 5, 1),
        load(35, b"scale"), abc("GETTABLE", 35, 30, 35),
        load(37, b"set"), abc("SELF", 35, 35, 37),
        load(37, 1.7), load(38, 0.35), abc("MUL", 38, 38, 34), abc("SUB", 37, 37, 38),
        abc("MOVE", 38, 37), load(39, 1), abc("CALL", 35, 5, 1),
    ]
    hide = [load(31, b"active"), abc("LOADBOOL", 32, 0), abc("SETTABLE", 30, 31, 32)]
    body = [
        abc("GETTABLE", 30, 24, 27),
        abc("LE", 0, 27, 26), jump(len(draw) + 1),
        *draw, jump(len(hide)), *hide,
    ]
    refresh = [
        load(24, POOL), abc("GETTABLE", 24, 2, 24),
        load(25, 99), abc("SUB", 25, 25, 21),
        load(26, 0), abc("LE", 1, 25, 26), jump(len(count) + 5),
        abc("EQ", 1, 6, 26), jump(3),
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
