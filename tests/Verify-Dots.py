"""Run the injected marker instructions with mock PDA meshes and volatile call frames."""

import operator
from pathlib import Path
import runpy
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
import completion_dots as dots
from pda_bundle import BIAS, OPCODES, abc

Constants = runpy.run_path(str(root / "Build-MapTools.py"))["Constants"]


def execute(code, registers, game, keys):
    pc = 0
    while pc < len(code):
        word = code[pc]
        pc += 1
        op = OPCODES[word & 63]
        a, b, c = word >> 24, (word >> 15) & 511, (word >> 6) & 511
        bx = (word >> 6) & 0x3ffff
        r = registers
        if op == "LOADK":
            r[a] = keys[bx]
        elif op == "GETGLOBAL":
            assert keys[bx] == b"Game"
            r[a] = game
        elif op == "LOADBOOL":
            r[a] = bool(b)
        elif op == "NEWTABLE":
            r[a] = {}
        elif op == "MOVE":
            r[a] = r[b]
        elif op == "GETTABLE":
            r[a] = r[b].get(r[c])
        elif op == "SETTABLE":
            r[a][r[b]] = r[c]
        elif op == "SELF":
            r[a + 1] = r[b]
            r[a] = r[b][r[c]]
        elif op == "CALL":
            result = r[a](*r[a + 1:a + b])
            assert len(result) == c - 1
            r[a:] = list(result) + [None] * (len(r) - a - len(result))
        elif op in ("EQ", "LE"):
            if getattr(operator, op.lower())(r[b], r[c]) != bool(a):
                pc += 1
        elif op == "JMP":
            pc += bx - BIAS
        elif op == "FORLOOP":
            r[a] += r[a + 2]
            if r[a] <= r[a + 1]:
                pc += bx - BIAS
        else:
            r[a] = {"SUB": operator.sub, "MUL": operator.mul}[op](r[b], r[c])
    assert pc == len(code)


def vector():
    def set_values(self, x, y, z):
        self["xyz"] = (x, y, z)
        return ()
    return {b"set": set_values}


def clone(mesh, active, parent, owner):
    return [{b"material": {b"pda_icons_dif": {}}, b"position": vector(), b"scale": vector()}]


def fragment(patch, pc):
    keys = Constants(type("Proto", (), {"constants": []}))
    original = [abc("MOVE", 0)] * pc
    original[687 if pc == 690 else 2211] = abc("FORLOOP", 0)
    return patch(original, keys)[pc:], keys.additions


setup, setup_keys = fragment(dots.setup, 690)
update, update_keys = fragment(dots.update, 2212)
objects = {}
initial = [None] * 39
initial[2] = objects
initial[12] = {b"clone": clone}
execute(setup, initial, {}, setup_keys)
pool = objects[dots.POOL]
assert len(pool) == 128 and not any(dot[b"active"] for dot in pool.values())


def point(game, index, *args):
    if index == 0:
        assert args == (120, -130, -3400)
        return [game["count"]]
    return (index, -index, 0.5, index % 2)


for menu, alpha, count in [(0, 0, 128), (11, 49, 3), (1, 0, 2), (0, 99, 20), (0, 0, 0)]:
    r = [None] * 54
    r[2], r[6], r[14], r[15], r[18], r[21] = objects, menu, 120, -130, -3400, alpha
    execute(update, r, {dots.METHOD: point, "count": count}, update_keys)
    for index, dot in pool.items():
        expected = index <= count and menu in (0, 11) and alpha < 99
        assert dot[b"active"] == expected
        if expected:
            assert dot[b"opacity"] == (99 - alpha) * 0.5
            assert dot[b"position"]["xyz"] == (index, -index, -54)
            assert dot[b"material"][b"pda_icons_dif"] == {b"positionU": 0, b"positionV": 6}
execute(update, r, {}, update_keys)
print("PASS: pooling, per-point opacity, placement, unused slots and missing native method.")
