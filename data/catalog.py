"""Join the JC2MapViewer settlement and object tables for the Steam PDA."""

from pathlib import Path
import struct
import sys
from xml.etree import ElementTree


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
    faction_items = set()
    for source_name, kind in (("ResourceItemHandler", "R"), ("SaveBitStorage", "B"), ("TriggerSaveHandler", "T")):
        tree = ElementTree.parse(source / (source_name + ".xml"))
        for oid, item in items(tree.getroot()):
            iid = int(item["iid"], 16)
            inverted = item.get("set") in ("true", "1")
            if oid == 0xFF07CBB3:
                if not inverted or iid in owners:
                    raise ValueError("Unexpected faction item")
                faction_items.add(iid)
                state = "F"
                px, py = float(item["x"]), float(item["y"])
                owner = min(centers, key=lambda key: (float(centers[key][0]) - px) ** 2 +
                                                     (float(centers[key][1]) - py) ** 2)
            elif iid in owners:
                state = "I" if inverted else kind
                owner = owners.pop(iid)
            else:
                continue
            x, y = centers[owner]
            rows.append(f"{iid:08X}{oid:08X},{ids[owner]:08X},{state},{item['x']},{item['y']},{x},{y}\n")
    if owners or len(faction_items) != 300 or len(rows) != 5664 or len(set(ids.values())) != 369:
        raise ValueError("Incomplete settlement catalog")
    return "".join(sorted(rows))


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(catalog(Path(__file__).parent / "JC2MapViewer"), encoding="ascii", newline="\n")
