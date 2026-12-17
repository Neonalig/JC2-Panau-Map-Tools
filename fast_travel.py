"""Add the stock extraction action to the PDA location details footer."""

from pda_bundle import abc, insert, jump


STOCK_DETAILS = "01bbc4f6c710991607d4e5972b0ad39c4ead174013d19945a1852b068f162ec4"
FRAME = b"map_fast_travel_frame"
LABEL = b"map_fast_travel_label"


def rk(keys, value):
    return 250 + keys.index(value)


def build_button(keys):
    def k(value):
        return rk(keys, value)

    def clone():
        return [
            abc("SELF", 9, 9, k(b"clone")), abc("LOADBOOL", 11, 0),
            abc("MOVE", 12, 8), abc("MOVE", 13, 0), abc("CALL", 9, 5, 2),
        ]

    return [
        abc("GETTABLE", 9, 2, k(b"back_frame")), *clone(),
        abc("SETTABLE", 2, k(FRAME), 9),
        abc("GETTABLE", 10, 9, k(b"position")), abc("SETTABLE", 10, k(b"x"), k(-235)),
        abc("GETTABLE", 10, 9, k(b"scale")), abc("GETTABLE", 11, 10, k(b"x")),
        abc("MUL", 11, 11, k(1.75)), abc("SETTABLE", 10, k(b"x"), 11),
        abc("SETTABLE", 9, k(b"menu"), k(10)), abc("SETTABLE", 9, k(b"sub_page"), k(b"no_sub_page")),
        abc("LOADBOOL", 10, 0), abc("SETTABLE", 9, k(b"active"), 10),
        keys.global_(10, b"add_element"), abc("MOVE", 11, 9), keys.global_(12, b"int_file_back_event"),
        abc("CALL", 10, 3, 1),
        abc("GETTABLE", 8, 2, k(b"block_out")), abc("GETTABLE", 9, 8, k(b"help_buttons")),
        abc("GETTABLE", 9, 9, k(b"help_button_back")), *clone(),
        abc("SETTABLE", 2, k(LABEL), 9), abc("SETTABLE", 9, k(b"textString"), k(b"Fast Travel")),
        abc("GETTABLE", 10, 9, k(b"position")), abc("SETTABLE", 10, k(b"x"), k(-235)),
        abc("SETTABLE", 10, k(b"y"), k(-23)),
        abc("LOADBOOL", 10, 0), abc("SETTABLE", 9, k(b"active"), 10),
    ]


def available(keys, reg):
    def k(value):
        return rk(keys, value)

    code = [abc("LOADBOOL", reg, 0), abc("LOADBOOL", reg + 1, 1)]
    stops = []
    for name, comparison in ((b"g_pc_gamepad", 1), (b"g_blackmarket", 1), (b"g_current_icon_is_settlement", 0)):
        code += [keys.global_(reg + 2, name), abc("EQ", comparison, reg + 2, reg + 1), jump(0)]
        stops.append(len(code) - 1)
    code += [keys.global_(reg + 1, b"Game"), abc("GETTABLE", reg + 2, reg + 1, k(b"CanMapExtract")),
             abc("EQ", 1, reg + 2, k(None)), jump(0)]
    stops.append(len(code) - 1)
    code += [abc("MOVE", reg + 3, reg + 1), keys.global_(reg + 4, b"current_jc_icon"),
             abc("CALL", reg + 2, 3, 2), abc("EQ", 0, reg + 2, k(1)), jump(1), abc("LOADBOOL", reg, 1)]
    for pc in stops:
        code[pc] = jump(len(code) - pc - 1)
    return code


def show_button(keys, objects, reg, check):
    def k(value):
        return rk(keys, value)

    body = available(keys, reg + 1) if check else [abc("LOADBOOL", reg + 1, 0)]
    # Fetch the frame before the call and the label after it because CALL reuses the upper registers.
    return [abc("GETTABLE", reg, objects, k(FRAME)), abc("EQ", 1, reg, k(None)), jump(len(body) + 3),
            *body, abc("SETTABLE", reg, k(b"active"), reg + 1), abc("GETTABLE", reg, objects, k(LABEL)),
            abc("SETTABLE", reg, k(b"active"), reg + 1)]


def handle_click(keys):
    def k(value):
        return rk(keys, value)

    action = [
        keys.global_(3, b"UI_CLICK_LEFT_DOWN"), abc("EQ", 0, 1, 3), jump(0),
        keys.global_(3, b"g_current_menu"), abc("EQ", 0, 3, k(10)), jump(0),
        *available(keys, 3), abc("LOADBOOL", 4, 1), abc("EQ", 0, 3, 4), jump(0),
        abc("GETUPVAL", 2, 1), abc("SELF", 3, 2, k(b"close")), abc("CALL", 3, 2, 1),
        abc("GETTABLE", 3, 2, k(b"parent")), abc("GETTABLE", 3, 3, k(b"parent")),
        abc("GETTABLE", 3, 3, k(b"layer_icons")), abc("GETTABLE", 3, 3, k(b"script_icons_beta")),
        abc("SELF", 3, 3, k(b"extract")), abc("CALL", 3, 2, 1), abc("RETURN", 0, 1),
    ]
    action = [jump(len(action) - pc - 2) if word == jump(0) else word for pc, word in enumerate(action)]
    return [abc("GETUPVAL", 2, 0), abc("GETTABLE", 2, 2, k(FRAME)),
            abc("EQ", 0, 0, 2), jump(len(action)), *action]


def patch(root, constants):
    setup, update, close, reset = (root.children[i] for i in (1, 3, 8, 9))
    click = setup.children[0]
    setup_keys = constants(setup)
    if setup.code[561] != abc("SELF", 8, 0, rk(setup_keys, b"reset")):
        raise ValueError("Stock location details setup changed")
    changes = [(setup, setup_keys.additions, insert(setup.code, 561, build_button(setup_keys)), 18)]
    keys = constants(update)
    update_code = insert(update.code, 133, show_button(keys, 2, 6, False), enter=True)
    update_code = insert(update_code, 16, show_button(keys, 2, 6, True))
    changes.append((update, keys.additions, update_code, 15))
    for proto, position, reg, stack in ((close, 1, 2, 6), (reset, 2, 3, 8)):
        keys = constants(proto)
        code = insert(proto.code, position, show_button(keys, 1, reg, False))
        changes.append((proto, keys.additions, code, stack))
    keys = constants(click)
    changes.append((click, keys.additions, insert(click.code, 0, handle_click(keys)), 8))
    return changes
