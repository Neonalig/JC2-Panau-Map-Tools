"""Join the JC2MapViewer settlement and object tables for the Steam PDA."""

from pathlib import Path
import struct
import sys
from xml.etree import ElementTree


FACTION_ITEMS = 0xFF07CBB3
BRIDGE_LIMBOS = 0x32B8193D
# Pickups, destructibles and SAM sites outside settlements. Bridge Limbos use L and inverted destructibles Y.
OUTSIDE = {"R": "O", "B": "X", "T": "S"}
CATALOG_SIZE = 6252


def stronghold_key(name):
    # JC2 uses Jenkins lookup3. The nine stronghold names fit in one block.
    raw = name.encode("ascii")
    mask = 0xffffffff
    values = [((0xdeadbeef + len(raw)) + word) & mask
              for word in struct.unpack("<III", raw.ljust(12, b"\0"))]
    for slot, bits in zip((2, 0, 1, 2, 0, 1, 2), (14, 11, 25, 16, 4, 14, 24)):
        prev = values[slot - 1]
        values[slot] = ((values[slot] ^ prev) - ((prev << bits) | (prev >> (32 - bits)))) & mask
    return values[2]


def items(node, oid=None):
    oid = node.get("oid", oid)
    if node.tag == "item":
        yield int(oid, 16), node.attrib
    for child in node:
        yield from items(child, oid)


def catalog(source):
    table = ElementTree.parse(source / "Settlements.xml")
    ids = {s.get("id"): int(s.get("index")) if "index" in s.attrib else stronghold_key(s.get("name"))
           for s in table.findall("settlement")}
    centers = {s.get("id"): (s.attrib["x"], s.attrib["y"]) for s in table.findall("settlement")}
    owners = {int(i.get("iid"), 16): s.get("id") for s in table.findall("settlementitems") for i in s}
    rows = []
    for source_name, kind in (("ResourceItemHandler", "R"), ("SaveBitStorage", "B"), ("TriggerSaveHandler", "T")):
        tree = ElementTree.parse(source / (source_name + ".xml"))
        for oid, item in items(tree.getroot()):
            iid = int(item["iid"], 16)
            inverted = item.get("set") in ("true", "1")
            if iid not in owners:
                # Targets outside every settlement take their owner from the live map.
                # The game shows faction items as map icons.
                if oid != FACTION_ITEMS:
                    state = OUTSIDE[kind] if oid != BRIDGE_LIMBOS else "L"
                    state = "Y" if inverted and state == "X" else state
                    rows.append(f"{iid:08X}{oid:08X},00000000,{state},{item['x']},{item['y']},{item['x']},{item['y']}\n")
                continue
            state = "I" if inverted else kind
            owner = owners.pop(iid)
            x, y = centers[owner]
            rows.append(f"{iid:08X}{oid:08X},{ids[owner]:08X},{state},{item['x']},{item['y']},{x},{y}\n")
    if owners or len(rows) != CATALOG_SIZE or len(set(ids.values())) != 369:
        raise ValueError("Incomplete settlement catalog")
    return "".join(sorted(rows))


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(catalog(Path(__file__).parent / "JC2MapViewer"), encoding="ascii", newline="\n")
