"""Derive the carrier-board XIAO footprint from Seeed's official SMD footprint.

Changes versus Seeed's XIAO-ESP32-S3-SMD:
- Pads 15-22 (MTDI/MTDO/EN/GND/MTMS/MTCK/USB_DN/USB_DP) and 25 (centre pad) are
  removed so no PCB copper can touch the module's bottom test pads.
- Pads 23 (VBAT) and 24 (GND) become plated through-holes (0.7 mm drill, no
  paste) so they can be soldered from the back of the carrier with an iron.
- Seeed's silkscreen and decorative User.N art are dropped (the module covers
  them); the reference text moves to F.Fab.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "lib" / "xiao.pretty" / "XIAO-ESP32-S3-SMD.kicad_mod"
DST = ROOT / "lib" / "fingertype.pretty" / "XIAO-ESP32-S3-SMD-BATPTH.kicad_mod"


def find_block(s, start):
    depth = 0
    for i in range(start, len(s)):
        if s[i] == "(":
            depth += 1
        elif s[i] == ")":
            depth -= 1
            if depth == 0:
                return i + 1
    raise ValueError("unbalanced")


def top_level_items(s):
    """Yield (start, end) of each direct child of the footprint s-expression."""
    i = s.index("\n\t(")
    while True:
        j = s.find("\n\t(", i)
        if j < 0:
            return
        end = find_block(s, j + 2)
        yield j + 1, end
        i = end


def main():
    s = SRC.read_text().replace("\r\n", "\n")  # Seeed ships CRLF
    keep = []
    last = 0
    pieces = []
    for a, b in top_level_items(s):
        item = s[a:b].lstrip()
        a = a + (len(s[a:b]) - len(item))
        drop = False
        m = re.match(r'\(pad "(\d+)"', item)
        if m and m.group(1) in {"15", "16", "17", "18", "19", "20", "21", "22", "25"}:
            drop = True
        if re.match(r"\(fp_(line|arc|poly|circle|rect|curve|text)", item) and \
                re.search(r'\(layer "(F\.SilkS|User\.\d)"\)', item):
            drop = True  # Seeed's silkscreen and decorative User.N art
        if m and m.group(1) in {"23", "24"}:
            item = item.replace("smd roundrect", "thru_hole roundrect", 1)
            item = re.sub(r"\(layers [^)]*\)", '(drill 0.7)\n\t\t(layers "*.Cu" "*.Mask")', item, 1)
        pieces.append(s[last:a])
        if not drop:
            pieces.append(item)
            keep.append(item[:20])
        last = b
    pieces.append(s[last:])
    out = "".join(pieces)
    out = out.replace('(footprint "XIAO-ESP32-S3-SMD"', '(footprint "XIAO-ESP32-S3-SMD-BATPTH"', 1)

    # No silkscreen for U1: everything inside the outline is hidden by the module
    # and the USB-C end sits on the board edge, which fixes the orientation.
    out = out.replace('(property "Reference" "REF**"\n\t\t(at 7.112 -21.336 0)\n\t\t(layer "F.SilkS")',
                      '(property "Reference" "REF**"\n\t\t(at 7.112 -21.336 0)\n\t\t(layer "F.Fab")', 1)
    assert '"F.SilkS"' not in out, "silkscreen left in U1"
    out = re.sub(r"\n\s*\n", "\n", out).rstrip()
    # Approximate block model (scripts/make_3d.py) for previews and fit checks.
    assert out.endswith(")") and "(model " not in out
    out = out[:-1].rstrip() + (
        '\n\t(model "${KIPRJMOD}/lib/3d/XIAO-ESP32-S3.wrl"\n'
        '\t\t(offset\n\t\t\t(xyz 0 0 0)\n\t\t)\n\t\t(scale\n\t\t\t(xyz 1 1 1)\n\t\t)\n'
        '\t\t(rotate\n\t\t\t(xyz 0 0 0)\n\t\t)\n\t)\n)\n')
    DST.parent.mkdir(parents=True, exist_ok=True)
    DST.write_text(out)
    print("wrote", DST.name, "items kept:", len(keep))


if __name__ == "__main__":
    main()
