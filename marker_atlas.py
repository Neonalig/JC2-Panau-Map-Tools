"""Place map markers in unused rows of the PDA icon atlas."""

from hashlib import sha256
from io import BytesIO
from math import exp, hypot
from struct import pack, unpack_from

from PIL import Image

from pda_bundle import bundle_member, patch_bundle, read_pc4


ATLAS = b"pda_icons_dif.dds"
TIN = b"hud_tin_dif.dds"
WIDTH = 512
BUBBLES = (25, 26, 24, 23, 13, 10)
BUBBLE_Y, BUBBLE_SIZE = 320, 40
GLASS_Y, GLASS_SIZE = 360, 24
COLORS = (0xff3333, 0x10ff40, 0xc030ff, 0x58ffee, 0xffc800, 0x3080ff)


def encode(image):
    output = BytesIO()
    image.save(output, format="DDS", pixel_format="DXT5")
    return output.getvalue()


def glass():
    image = Image.new("RGBA", (len(COLORS) * GLASS_SIZE, GLASS_SIZE))
    for kind, color in enumerate(COLORS):
        base = tuple(color >> bit & 255 for bit in (16, 8, 0))
        for y in range(GLASS_SIZE):
            for x in range(GLASS_SIZE):
                u, v = (x - 11.5) / 10, (y - 11.5) / 10
                radius = hypot(u, v)
                if radius > 1.1:
                    continue
                if radius > 0.97:
                    rgb = (12, 16, 22)
                elif radius > 0.86:
                    rgb = (236, 246, 255)
                else:
                    shade = 0.99 - 0.32 * max(v, 0) - 0.16 * radius ** 2
                    glint = exp(-((u + 0.29) ** 2 / 0.14 + (v + 0.48) ** 2 / 0.037))
                    edge = max(0, (v - 0.54) * 1.8)
                    light = min(1, glint + edge)
                    rgb = tuple(round((1 - light) * shade * c + light * 255) for c in base)
                image.putpixel((kind * GLASS_SIZE + x, y), (*rgb, min(255, round((1.1 - radius) * 2550))))
    return encode(image)[128:]


def source(game):
    dds = bundle_member(read_pc4(game, 0x481771EE), TIN)
    if len(dds) != 128 + WIDTH * 128 * 4 or unpack_from("<II", dds, 12) != (128, WIDTH):
        raise ValueError("Unexpected HUD atlas dimensions")
    return dds


def rows():
    # A DXT5 block is 16 bytes and covers 4x4 pixels.
    for y in range(0, BUBBLE_SIZE, 4):
        for index, slot in enumerate(BUBBLES):
            dest = 128 + (BUBBLE_Y + y) * WIDTH + index * BUBBLE_SIZE * 4
            src = 128 + (slot // 12 * BUBBLE_SIZE + y) * WIDTH + slot % 12 * BUBBLE_SIZE * 4
            yield dest, src, BUBBLE_SIZE * 4, b""
    dots = glass()
    stride = len(COLORS) * GLASS_SIZE
    for y in range(0, GLASS_SIZE, 4):
        yield 128 + (GLASS_Y + y) * WIDTH, None, stride * 4, dots[y * stride:(y + 4) * stride]


def check(atlas):
    if len(atlas) != 128 + WIDTH ** 2 or atlas[84:88] != b"DXT5":
        raise ValueError("Expected the 512x512 DXT5 PDA icon atlas")


def operation(game, stock):
    """Reference compressed HUD blocks at runtime. Only glass artwork is literal."""
    atlas = bundle_member(stock, ATLAS)
    check(atlas)
    delta = bytearray(b"JCD1" + pack("<I", len(atlas)))
    cursor = 0
    for dest, src, size, literal in rows():
        if dest > cursor:
            delta.extend(pack("<II", cursor, dest - cursor))
        delta.extend(pack("<II", 0xffffffff if src is None else len(atlas) + src, size))
        delta.extend(literal)
        cursor = dest + size
    delta.extend(pack("<II", cursor, len(atlas) - cursor))
    return {
        "op": "patch-member", "member": ATLAS.decode(), "expect_sha256": sha256(atlas).hexdigest(),
        "source_asset": "main_menu.blz", "source_member": TIN.decode(), "source_format": "dxt5",
        "source_sha256": sha256(source(game)).hexdigest(), "payload_sha256": sha256(delta).hexdigest(),
    }, delta


def patch(game, bundle):
    def edit(atlas):
        check(atlas)
        result = bytearray(atlas)
        hud = encode(Image.open(BytesIO(source(game))))
        for dest, src, size, literal in rows():
            result[dest:dest + size] = literal if src is None else hud[src:src + size]
        return bytes(result)

    return patch_bundle(bundle, edit, ATLAS)
