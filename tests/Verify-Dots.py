"""Run the injected marker instructions with mock PDA meshes and volatile call frames."""

from math import isclose
import operator
from pathlib import Path
import runpy
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
import completion_dots as dots
import fast_travel
from pda_bundle import BIAS, OPCODES, abc, patch_bundle, patch_script, read_pda

tools = runpy.run_path(str(root / "Build-MapTools.py"))
Constants = tools["Constants"]


def execute(code, registers, game, keys, upvalues=()):
    r = registers

    def operand(index):
        return keys[index - 250] if index >= 250 else r[index]

    pc = 0
    while pc < len(code):
        word = code[pc]
        pc += 1
        op = OPCODES[word & 63]
        a, b, c = word >> 24, (word >> 15) & 511, (word >> 6) & 511
        bx = (word >> 6) & 0x3ffff
        if op == "LOADK":
            r[a] = keys[bx]
        elif op == "GETGLOBAL":
            r[a] = game if keys[bx] == b"Game" else game[keys[bx]]
        elif op == "SETGLOBAL":
            game[keys[bx]] = r[a]
        elif op == "UNM":
            r[a] = -r[b]
        elif op == "LOADBOOL":
            r[a] = bool(b)
        elif op == "NEWTABLE":
            r[a] = {}
        elif op == "MOVE":
            r[a] = r[b]
        elif op == "GETUPVAL":
            r[a] = upvalues[b]
        elif op == "GETTABLE":
            r[a] = r[b].get(operand(c))
        elif op == "SETTABLE":
            r[a][operand(b)] = operand(c)
        elif op == "SELF":
            r[a + 1] = r[b]
            r[a] = r[b][operand(c)]
        elif op == "CALL":
            result = r[a](*r[a + 1:a + b])
            assert len(result) == c - 1
            r[a:] = list(result) + [None] * (len(r) - a - len(result))
        elif op in ("EQ", "LE", "LT"):
            if getattr(operator, op.lower())(operand(b), operand(c)) != bool(a):
                pc += 1
        elif op == "JMP":
            pc += bx - BIAS
        elif op == "FORLOOP":
            r[a] += r[a + 2]
            if r[a] <= r[a + 1]:
                pc += bx - BIAS
        elif op == "RETURN":
            return
        else:
            r[a] = {"SUB": operator.sub, "MUL": operator.mul, "ADD": operator.add, "DIV": operator.truediv}[op](operand(b), operand(c))
    assert pc == len(code)


def vector():
    def set_values(self, x, y, z):
        self[b"x"] = x
        self["xyz"] = (x, y, z)
        return ()
    return {b"set": set_values}


def clone(mesh, active, parent, owner):
    return [{b"material": {b"pda_icons_dif": {}}, b"position": vector(), b"scale": vector()}]


def fragment(patch, pc):
    keys = Constants(type("Proto", (), {"constants": []}))
    original = [abc("MOVE", 0)] * (pc + 1)
    original[687 if pc == 690 else 2021] = abc("FORLOOP" if pc == 690 else "LOADK", 0)
    return patch(original, keys)[pc:-1], keys.additions


setup, setup_keys = fragment(dots.setup, 690)
update, update_keys = fragment(dots.update, 2021)
objects = {}
initial = [None] * 39
initial[2] = objects
initial[12] = {b"clone": clone}
color = {b"new": lambda self, *rgb: [rgb]}
execute(setup, initial, {b"Color": color}, setup_keys)
pool = objects[dots.POOL]
assert len(pool) == dots.POOL_SIZE * dots.KINDS and not any(dot[b"active"] for dot in pool.values())


def point(game, index, *args):
    if index == 0:
        # The plugin keeps only objectives once the settlement dot opacity reaches zero.
        assert args == (120, -130, tools["CLOSE_Z"], None, None, 99 - game["alpha"])
        return [game["count"]]
    return (index, -index, 0.5, (index + game["count"]) % dots.KINDS)


for menu, alpha, count in [(0, 0, 128), (11, 49, 3), (1, 0, 2), (0, 99, 20), (0, 100, 5), (0, 0, 0)]:
    r = [None] * 54
    r[2], r[6], r[14], r[15], r[18], r[21] = objects, menu, 120, -130, tools["CLOSE_Z"], alpha
    execute(update, r, {dots.METHOD: point, "count": count, "alpha": alpha}, update_keys)
    for slot, dot in pool.items():
        resource, offset = divmod(slot - 1, dots.POOL_SIZE)
        index = offset + 1
        expected = index <= count and menu in (0, 11) and resource == (index + count) % dots.KINDS
        assert dot[b"active"] == expected
        if expected:
            assert dot[b"material"].get(b"diffuse") == (
                (255, 0, 0), (16, 255, 64), (192, 48, 255), None, (255, 200, 0), (255, 64, 176))[resource]
            opacity = 50 if resource == dots.OBJECTIVE else (99 - alpha) * 0.5
            if resource == 1:
                assert alpha >= 99 or opacity < dot[b"opacity"] <= 99
                opacity *= 1 + 0.4 * (1 - opacity / 99)
            assert isclose(dot[b"opacity"], opacity)
            assert dot[b"position"]["xyz"] == (index, -index, -54)
            assert dot[b"material"][b"pda_icons_dif"] == {b"positionU": 0, b"positionV": 6}
execute(update, r, {}, update_keys)


def run(name, r, game, *args):
    keys = Constants(type("Proto", (), {"constants": []}))
    execute(tools[name](keys, *args), r, game, keys.additions)


start, near = tools["STOCK_CLOSE_Z"], tools["CLOSE_Z"]
minimum = tools["MIN_SCREEN_SCALE"]
floor = minimum * near / start
for size, intercept, slope in ((19, 4, 0.00024), (23, 22, 0.00024), (27, 4.5, 0.0009)):
    base = intercept - start * slope
    for z in (-39800, -12760, start, -5999, -5000, -4000, -3000, near, -4000, start, -15000):
        r = [None] * 54
        native = intercept - z * slope
        r[18], r[size] = z, native
        run("scale_icon", r, {}, size, base)
        assert r[18] == z
        if z <= start:
            assert r[size] == native
        else:
            screen = r[size] / base * start / z
            assert isclose(screen, 1 - (1 - minimum) * (z - start) / (near - start))

r[2] = {b"rico": {b"scale": {b"x": 9}}}
r[27] = 9
seen = []
run("arrow_trace", r, {dots.METHOD: lambda game, *args: seen.append(args) or ()})
assert seen == [(-2, -15000, 9, 9)]
run("arrow_trace", r, {})


scaled, constants = fragment(lambda code, keys: dots.update(code, keys, tools["scale_icon"](keys, 37)), 2021)
r = [None] * 54
r[2], r[6], r[14], r[15], r[18], r[21] = objects, 0, 120, -130, tools["CLOSE_Z"], 0
execute(scaled, r, {dots.METHOD: point, "count": 9, "alpha": 0}, constants)
for slot, size in ((513, dots.OBJECTIVE_SCALE), (642, 1.7), (3, 1.7), (132, 1.35)):
    x, y, depth = pool[slot][b"scale"]["xyz"]
    assert x == y and isclose(x, size * floor) and depth == 1


keys = Constants(type("Proto", (), {"constants": []}))
branch = [abc("MOVE", 0)] * 2029 + [abc("EQ", 0, 25, 26), dots.jump(1), abc("LOADBOOL", 24, 1)]
branch[2021] = keys.load(22, 0)
fixed = tools["fixed_icons"](branch, keys, tools["scale_icon"](keys, 27))[2029:]
for zoomed, kind, size in ((True, 1, None), (False, 13, 2.2), (False, 1, 4)):
    icon = {b"scale": vector()}
    for factor in (1, floor, floor, 1):
        r = [None] * 54
        r[2] = {b"icon": {1: icon}}
        r[18] = -6000 if factor == 1 else tools["CLOSE_Z"]
        r[22], r[25], r[26] = 1, zoomed, True
        execute(fixed, r, {b"type": kind}, keys.additions)
        assert bool(r[24]) == zoomed
        if not zoomed:
            x, y, depth = icon[b"scale"]["xyz"]
            assert x == y and isclose(x, size * factor) and depth == 1


def location(game, index, x, y):
    assert index == -1 and y == 220
    return [0.75 if x == 100 else 0]


for alpha in (0, 49, 99):
    for method in ({}, {dots.METHOD: location}):
        r = [None] * 54
        r[1] = {b"icon_coord_x": {1: 100, 2: 200}, b"icon_coord_y": {1: 220, 2: 220}}
        r[2] = {b"icon": {1: {}, 2: {}}, b"icon_parenten": {b"opacity": 100}}
        r[21] = alpha
        for icon in (1, 2):
            r[22] = icon
            run("location_opacity", r, method)
            reveal = 0.75 if icon == 1 and method else 0
            assert r[2][b"icon"][icon][b"opacity"] == 99 - reveal * (99 - alpha)
            assert r[2][b"icon_parenten"][b"opacity"] == 100

for fps in (30, 60, 144, 240):
    r = [None] * 54
    r[3] = 0.01
    run("frame_delta", r, {})
    assert r[3] == 0.01
    run("frame_delta", r, {b"GetMapDelta": lambda game: [1 / fps]})
    assert abs(r[3] * fps - 1) < 1e-6
    for fix in (False, True):
        for invert in (False, True):
            for pad, drag in ((True, False), (False, False), (False, True)):
                r[17], r[23] = 1, 1 / fps
                run("mouse_zoom", r, {b"g_pc_gamepad": pad, b"g_grab_zoom_map": drag},
                    {"FrameRateFix": fix, "InvertWheel": invert})
                sign = -1 if invert and not (pad or drag) else 1
                assert r[23] == sign / (60 if fix and not pad else fps)


def cursor_step(center, cursor, before, after, axis=1, blocked=None):
    game = {name: name == blocked for name in (b"g_pc_gamepad", b"g_grab_map", b"g_grab_zoom_map")}
    game[b"marker_world_pos_x"], game[b"marker_world_pos_y"] = center
    r = [None] * 54
    r[2] = {b"map_cam": {b"position": {b"z": before}}}
    r[4], r[5] = center
    r[17], r[22] = axis, after
    r[23], r[24], r[25] = *cursor, -39800 / after
    run("cursor_zoom", r, game)
    assert r[22:26] == [after, *cursor, -39800 / after]
    assert r[4:6] == [game[b"marker_world_pos_x"], game[b"marker_world_pos_y"]]
    return tuple(r[4:6])


def stock_hit(center, cursor, z):
    return tuple(c + p / 0.015625 / (-39800 / z) for c, p in zip(center, cursor))


center = (600, -1000)
assert cursor_step((600, -1250), (0, -250), -39800, tools["CLOSE_Z"]) == (600, -16384)
for aspect in (4 / 3, 16 / 9, 21 / 9, 32 / 9):
    cursor = (60 * aspect, -250)
    for before, after in ((-39800, tools["CLOSE_Z"]), (tools["CLOSE_Z"], -6000), (-6000, -6000)):
        moved = cursor_step(center, cursor, before, after)
        old_hit = stock_hit(center, cursor, before)
        new_hit = stock_hit(moved, cursor, after)
        assert all(abs(a - b) < 1e-6 for a, b in zip(old_hit, new_hit))
        restored = cursor_step(moved, cursor, after, before, -1)
        assert all(abs(a - b) < 1e-6 for a, b in zip(center, restored))
    for blocked in (b"g_pc_gamepad", b"g_grab_map", b"g_grab_zoom_map"):
        assert cursor_step(center, cursor, -8000, tools["CLOSE_Z"], blocked=blocked) == center
    assert cursor_step(center, cursor, -8000, tools["CLOSE_Z"], axis=0) == center
assert cursor_step((16000, -16000), (100, -200), -9000, tools["CLOSE_Z"]) == (16384, -16384)
assert cursor_step(center, (0, 0), -9000, tools["CLOSE_Z"]) == center

# Edge panning must not displace the anchor during a wheel tick.
r = [None] * 54
r[14], r[15], r[17] = 0, 0, 1
run("edge_pan", r, {b"g_pc_gamepad": False, b"g_grab_map": False, b"g_grab_zoom_map": False}, True)
assert r[14:16] == [0, 0]


def verify_clicks(keys, code):
    state = {b"last_button_down": {1: False}}
    selected = []
    icon = {b"mouse_delegate": lambda target, event: selected.append(event) or ()}

    def frame(down, x=0, hit=icon):
        r = [None] * 28
        r[0], r[7] = state, hit
        execute(code, r, {b"GetMouseButton": lambda game, button: [down],
                          b"GetCursorPos": lambda game, fov, near: [x, 0],
                          b"g_pc_gamepad": False, b"UI_CLICK_LEFT_DOWN": 4}, keys)

    frame(True)
    frame(True, 0.001)
    assert not selected
    frame(False, 0.001)
    assert selected == [4]
    frame(True)
    frame(True, 0.03)
    frame(False)
    frame(True)
    frame(False, 0.03)
    frame(True, hit=None)
    frame(True)
    frame(False)
    frame(True)
    frame(True, hit=None)
    frame(False)
    assert selected == [4]


keys = Constants(type("Proto", (), {"constants": []}))
verify_clicks(keys.additions, tools["icon_click"](keys))


def verify_fast_travel():
    keys = Constants(type("Proto", (), {"constants": []}))
    show = fast_travel.show_button(keys, 2, 6, True)
    click = fast_travel.handle_click(keys)
    actions = []
    frame, label = {}, {}
    objects = {fast_travel.FRAME: frame, fast_travel.LABEL: label}
    icons = {b"extract": lambda self: actions.append("extract") or []}
    details = {b"close": lambda self: actions.append("close") or [],
               b"parent": {b"parent": {b"layer_icons": {b"script_icons_beta": icons}}}}
    game = {b"g_pc_gamepad": False, b"g_blackmarket": False, b"g_current_icon_is_settlement": True,
            b"g_current_menu": 10, b"UI_CLICK_LEFT_DOWN": 4, b"current_jc_icon": 176,
            b"CanMapExtract": lambda game, target: [int(target == 176)]}
    for setting, value in ((b"g_pc_gamepad", True), (b"g_blackmarket", True),
                           (b"g_current_icon_is_settlement", False), (b"current_jc_icon", 12), (None, None)):
        current = game | ({setting: value} if setting else {})
        registers = [None] * 15
        registers[2] = objects
        execute(show, registers, current, keys.additions)
        assert frame[b"active"] == label[b"active"] == (setting is None)
        registers[0], registers[1] = frame, 4
        execute(click, registers, current, keys.additions, (objects, details))
        assert actions == (["close", "extract"] if setting is None else [])


verify_fast_travel()


def verify_stock_zoom(asset):
    def mouse(script):
        proto, _, _, _ = tools["icon_mouse"](script, True)[0]
        keys = Constants(proto)
        click = tools["icon_click"](keys)
        verify_clicks(proto.constants + keys.additions, click)
        return []

    patch_script(asset, tools["STOCK_ICON_MOUSE"], mouse)
    def inspect(script):
        update = script.children[4]
        stock = update.code
        for closer in (False, True):
            for mode in (0, 1, 2):
                keys = Constants(update)
                code = tools["settlement_fade"](stock.copy(), keys, closer, mode)
                constants = keys.original + keys.additions
                update_icons = code[1999:code.index(stock[2435], 2435)]
                mesh = vector()
                icons = {i: {b"scale": vector()} for i in range(1, 5)}
                for z in (-39800, -8000, -6001, -6000, -5999, -5520.7, -4000, -3206.3, -2000, -6000):
                    r = [None] * 54
                    r[1] = {b"no_icons": 4, b"icon_zoomscale": {1: True, 2: True, 3: True, 4: False},
                            b"icon_type": {1: 7, 2: 2, 3: 4, 4: 13}, b"icon_legend_id": {1: 5, 3: 4},
                            b"agency_mission_backdrop_index": {1: 2}, b"scale": 1, b"icon_blenk_cnt": 0}
                    backdrop = vector()
                    r[2] = {b"map_cam": {b"position": {b"z": z}}, b"rico": {b"scale": mesh},
                            b"icon": icons, b"agency_mission_backdrop": {1: {b"scale": backdrop}},
                            b"clouds": {}, b"icon_parenten": {}, b"region_parent": {},
                            b"aoi_parent": {}, b"aoi_lines_parent": {}}
                    r[3], r[8] = 0.016, 99
                    r[6] = 0
                    execute(update_icons, r, {b"type": 13, b"g_current_menu": 0, b"math": {b"sin": lambda angle: [0]},
                            b"move_to_target": lambda current, target, speed: [target]}, constants)
                    factor = (z / start) * (1 - 0.3 * (z - start) / (near - start))
                    player = closer and mode != 0 and z > start
                    expected = 9.9 * factor if player else 4.5 - 0.0009 * z
                    assert isclose(mesh[b"x"], expected, rel_tol=1e-6)
                    expected = 5.44 * factor if player and mode == 2 else 4 - 0.00024 * z
                    assert isclose(r[19], expected, rel_tol=1e-6)
                    assert isclose(r[20], expected * 1.5, rel_tol=1e-6)
                    for i, multiplier in enumerate((0.65, 1.5, 1 / 1.3), 1):
                        assert isclose(icons[i][b"scale"][b"x"], expected * multiplier, rel_tol=1e-6)
                    assert isclose(backdrop[b"x"], expected * 1.5 * 1.05, rel_tol=1e-6)
                    if closer and mode == 2:
                        assert isclose(icons[4][b"scale"][b"x"], 2.2 * (factor if player else 1), rel_tol=1e-6)
        return []

    return patch_script(asset, tools["STOCK_MAP"], inspect)


def verify_snapping(asset):
    def inspect(root):
        changes = tools["map_controls"](root, tools["DEFAULTS"] | {"ShrinkIcons": 2})
        patched = {id(proto): (proto.constants + additions, code) for proto, additions, code, _ in changes}
        for index, fields in ((19, (b"coll_box_target_x", b"coll_box_target_y")), (20, (b"old_tests_x", b"old_tests_y"))):
            constants, code = patched[id(root.children[index])]
            for snap in (True, False):
                placed, requests = [], []
                game = {
                    b"PlaceWayPoint": lambda self, x, z, y: placed.append((x, z)) or (),
                    b"GetWayPoint": lambda self: (True, 0, 0, 300),
                    b"g_current_icon_is_settlement": False,
                    b"play_sound": lambda sound: (),
                }
                if snap:
                    game[dots.METHOD] = lambda self, index, x, y, z: requests.append((index, x, y, z)) or (x + 5, y - 7)
                state = {b"current_icon": -1, b"debug": False, b"collide_pc": False, fields[0]: 100, fields[1]: 200}
                owner = {b"waypoint": {b"position": vector()}, b"map_cam": {b"position": {b"z": -6000}}}
                frame = {b"o": owner, b"v": state}
                r = [None] * 64
                r[0] = frame
                execute(code, r, game, constants)
                expected = (105, 193) if snap else (100, 200)
                assert placed == [(expected[0], -expected[1])]
                assert owner[b"waypoint"][b"position"]["xyz"][:2] == expected, (index, snap, owner[b"waypoint"][b"position"]["xyz"], expected)
                assert requests == ([(-4, 100, 200, -6000)] if snap else [])
                assert state[fields[0]] == 100 and state[fields[1]] == 200
        return []

    return patch_script(asset, tools["STOCK_MAP"], inspect)


if len(sys.argv) == 2:
    game = Path(sys.argv[1])
    patch_bundle(read_pda(game), verify_stock_zoom)
    patch_bundle(read_pda(game), verify_snapping)
    assert tools["build"](game, None, tools["DEFAULTS"] | {"ShrinkIcons": 2})
    print("PASS: stock arrow and icon instructions in all six zoom and shrink combinations.")
    print("PASS: mouse and controller GPS markers snap to dots.")
print("PASS: dots, location opacity, timing, mouse controls and fast travel eligibility and dispatch.")
