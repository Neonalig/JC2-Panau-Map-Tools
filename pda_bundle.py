"""Read and patch a local Steam JC2 PDA bundle."""

from dataclasses import dataclass
from hashlib import sha256
from pathlib import Path
from struct import iter_unpack, pack, pack_into, unpack_from
import zlib


LUA_HEADER = bytes.fromhex("1b4c7561500104040406080909043bafef4b")
PDA_HASH = 0x1F82FB11
LIMIT = 16 * 1024 * 1024
SARC = b"\x04\0\0\0SARC\x02\0\0\0"
OPCODES = (
    "MOVE LOADK LOADBOOL LOADNIL GETUPVAL GETGLOBAL GETTABLE SETGLOBAL SETUPVAL "
    "SETTABLE NEWTABLE SELF ADD SUB MUL DIV POW UNM NOT CONCAT JMP EQ LT LE TEST "
    "CALL TAILCALL RETURN FORLOOP TFORLOOP TFORPREP SETLIST SETLISTO CLOSE CLOSURE"
).split()
BRANCHES = {OPCODES.index(name) for name in ("JMP", "FORLOOP", "TFORPREP")}
BIAS = 131071
OPERAND_MASK = 0x3FFFF


def u32(data, offset=0):
    return unpack_from("<I", data, offset)[0]


def integer(value):
    return pack("<I", value)


def read_pda(game):
    return read_pc4(game, PDA_HASH)


def read_pc4(game, asset_hash):
    table = game / "archives_win32" / "pc4.tab"
    data = table.read_bytes()
    if data[:4] != b"\0\x08\0\0":
        raise ValueError("Unsupported Steam archive table")
    matches = [(offset, size) for key, offset, size in iter_unpack("<III", data[4:]) if key == asset_hash]
    if len(matches) != 1 or not 0 < matches[0][1] <= LIMIT:
        raise ValueError(f"Steam bundle {asset_hash:08x} was not found")
    offset, size = matches[0]
    with table.with_suffix(".arc").open("rb") as archive:
        archive.seek(offset)
        content = archive.read(size)
    if len(content) != size:
        raise ValueError("Truncated Steam archive")
    return content


def locate_member(content, member):
    if not content.startswith(SARC):
        stream = zlib.decompressobj()
        content = stream.decompress(content, LIMIT + 1)
        if not stream.eof or stream.unused_data or len(content) > LIMIT:
            raise ValueError("Invalid PDA compression")
    directory_end = 16 + u32(content, 12)
    cursor = 16
    previous_end = directory_end
    entries = []
    while cursor < directory_end and (size := u32(content, cursor)):
        name_end = cursor + 4 + size
        if name_end + 8 > directory_end:
            raise ValueError("Invalid PDA directory entry")
        name = content[cursor + 4:name_end]
        start, length = unpack_from("<II", content, name_end)
        if not previous_end <= start <= len(content) - length:
            raise ValueError("Invalid PDA member")
        entries.append((name, name_end, start, length))
        previous_end = start + length
        cursor = name_end + 8

    found = [(field, start, size) for name, field, start, size in entries if name.lower() == member]
    if len(found) != 1:
        raise ValueError(f"Expected one {member!r} member")
    return content, entries, found[0]


def bundle_member(content, member):
    content, _, (_, start, size) = locate_member(content, member)
    return content[start:start + size]


def patch_bundle(content, patch, member=b"pda.agui"):
    content, entries, (field, start, size) = locate_member(content, member)
    replacement = patch(content[start:start + size])
    growth = len(replacement) - size
    result = bytearray(content[:start] + replacement + content[start + size:])
    pack_into("<I", result, field + 4, len(replacement))
    for _, other_field, offset, _ in entries:
        if other_field > field:
            pack_into("<I", result, other_field, offset + growth)
    return zlib.compress(result, level=9)


@dataclass
class Prototype:
    stack: int
    constants_start: int
    constants_end: int
    code_start: int
    end: int
    debug: bool
    constants: list
    children: list
    code: list


class Chunk:
    def __init__(self, data, start):
        self.data = data
        self.cursor = start + len(LUA_HEADER)

    def number(self):
        result = u32(self.data, self.cursor)
        self.cursor += 4
        return result

    def string(self):
        size = self.number()
        start = self.cursor
        self.cursor += size
        return self.data[start:self.cursor - 1] if size else None

    def constant(self):
        kind = self.data[self.cursor]
        self.cursor += 1
        if kind == 0:
            return None
        if kind == 4:
            return self.string()
        if kind == 3:
            value = unpack_from("<f", self.data, self.cursor)[0]
            self.cursor += 4
            return value
        raise ValueError("Unsupported Lua constant")

    def prototype(self):
        self.string()
        self.cursor += 8
        stack = self.cursor - 1
        lines = self.number()
        self.cursor += lines * 4
        locals_count = self.number()
        for _ in range(locals_count):
            self.string()
            self.cursor += 8
        for _ in range(self.number()):
            self.string()

        constants_start = self.cursor
        constants = [self.constant() for _ in range(self.number())]
        constants_end = self.cursor
        children = [self.prototype() for _ in range(self.number())]
        code_start = self.cursor
        code = [self.number() for _ in range(self.number())]
        return Prototype(stack, constants_start, constants_end, code_start, self.cursor,
                         bool(lines or locals_count), constants, children, code)


def abc(op, a, b=0, c=0):
    return OPCODES.index(op) | a << 24 | b << 15 | c << 6


def abx(op, a, operand):
    return OPCODES.index(op) | a << 24 | operand << 6


def jump(distance):
    return abx("JMP", 0, BIAS + distance)


def insert(code, position, extra, enter=False):
    def moved(pc):
        return pc + (len(extra) if pc >= position else 0)

    updated = code.copy()
    for pc, word in enumerate(code):
        if word & 63 in BRANCHES:
            target = pc + 1 + ((word >> 6) & OPERAND_MASK) - BIAS
            destination = target if enter and target == position else moved(target)
            operand = BIAS + destination - moved(pc) - 1
            if not 0 <= operand <= OPERAND_MASK:
                raise ValueError("Lua branch out of range")
            updated[pc] = (word & ~(OPERAND_MASK << 6)) | operand << 6
    return updated[:position] + extra + updated[position:]


def lua_constant(value):
    if value is None:
        return bytes(1)
    if isinstance(value, bytes):
        return b"\x04" + integer(len(value) + 1) + value + b"\0"
    return b"\x03" + pack("<f", value)


def patch_script(asset, digest, edit):
    if asset[8:16] != b"AnarkBGF":
        raise ValueError("Unsupported PDA asset format")
    end = 0x20 + u32(asset, 0x20)
    block = 0x28
    for _ in range(u32(asset, 0x24)):
        size = u32(asset, block)
        if not 24 <= size <= end - block:
            raise ValueError("Invalid Anark block size")
        block_end = block + size
        start = asset.find(LUA_HEADER, block, block_end)
        if start >= block + 4:
            length = u32(asset, start - 4)
            if start + length <= block_end and sha256(asset[start:start + length]).hexdigest() == digest:
                root = Chunk(asset, start).prototype()
                if root.end != start + length:
                    raise ValueError("Invalid Lua chunk length")
                result = bytearray(asset)
                changes = []
                for proto, additions, code, stack in sorted(edit(root), key=lambda change: -change[0].stack):
                    if proto.debug:
                        raise ValueError("Unsupported Lua debugging information")
                    child_growth = sum(delta for offset, delta in changes if offset < proto.code_start)
                    code_start = proto.code_start + child_growth
                    proto_end = proto.end + child_growth
                    replacement = bytes([max(stack, asset[proto.stack])])
                    replacement += asset[proto.stack + 1:proto.constants_start]
                    replacement += integer(len(proto.constants) + len(additions))
                    replacement += asset[proto.constants_start + 4:proto.constants_end]
                    replacement += b"".join(map(lua_constant, additions))
                    replacement += result[proto.constants_end:code_start]
                    replacement += integer(len(code)) + b"".join(map(integer, code))
                    result[proto.stack:proto_end] = replacement
                    changes.append((proto.stack, len(replacement) - (proto_end - proto.stack)))
                growth = len(result) - len(asset)
                for field in (0x20, block, start - 4):
                    pack_into("<I", result, field, u32(asset, field) + growth)
                if Chunk(result, start).prototype().end != start + length + growth:
                    raise ValueError("Patched Lua chunk did not validate")
                return bytes(result)
        block = block_end
    raise ValueError("Expected stock PDA script was not found")
