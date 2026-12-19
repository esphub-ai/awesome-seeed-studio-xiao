"""Generate the KiCad 9 schematic and project symbol library from netlist.py.

Connections are made with net labels placed exactly on pin endpoints, so the
schematic is guaranteed to match netlist.py (verified later by ERC and DRC
schematic parity).
"""
import re
import sys
import uuid
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from netlist import NOT_IN_BOM, PARTS, PROJECT, ZW111_PINS, ZW111_WIRE  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SYMDIR = Path("/usr/share/kicad/symbols")
SEEED = ROOT / "lib" / "Seeed_Studio_XIAO_Series.kicad_sym"
ROOT_UUID = str(uuid.uuid5(uuid.NAMESPACE_URL, PROJECT + "/root"))


def uid(*key):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, PROJECT + "/" + "/".join(key)))


def block(text, start):
    depth = 0
    for i in range(start, len(text)):
        c = text[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    raise ValueError("unbalanced")


def lib_symbol(path, name):
    text = Path(path).read_text()
    i = text.find('\t(symbol "%s"\n' % name)
    if i < 0:
        raise KeyError(name)
    return block(text, i + 1)


def flatten_ao3401a():
    base = lib_symbol(SYMDIR / "Transistor_FET.kicad_sym", "TP0610T")
    base = base.replace('(symbol "TP0610T"', '(symbol "AO3401A"', 1)
    base = base.replace('"TP0610T_', '"AO3401A_')
    base = re.sub(r'(\(property "Value" )"TP0610T"', r'\1"AO3401A"', base)
    base = re.sub(r'(\(property "Datasheet" )"[^"]*"',
                  r'\1"http://www.aosmd.com/pdfs/datasheet/AO3401A.pdf"', base)
    base = re.sub(r'(\(property "Description" )"[^"]*"',
                  r'\1"-4.0A Id, -30V Vds, P-Channel MOSFET, SOT-23"', base)
    return base


def xiao_symbol():
    sym = lib_symbol(SEEED, "XIAO-ESP32-S3-SMD")
    sym = sym.replace('(symbol "XIAO-ESP32-S3-SMD"', '(symbol "XIAO-ESP32-S3-SMD-BATPTH"', 1)
    sym = sym.replace('"XIAO-ESP32-S3-SMD_', '"XIAO-ESP32-S3-SMD-BATPTH_')
    # Seeed's library is saved by a newer KiCad; drop tokens KiCad 9 cannot parse.
    sym = re.sub(r'\s*\((in_pos_files|duplicate_pin_numbers_are_jumpers|show_name|do_not_autoplace) \w+\)',
                 '', sym)
    # Drop the bottom test pads that the carrier footprint intentionally omits.
    for num in ["15", "16", "17", "18", "19", "20", "21", "22", "25"]:
        while True:
            m = re.search(r'\(pin \w+ \w+\s+\(at [^)]*\)(?:(?!\(pin ).)*?\(number "%s"' % num,
                          sym, re.S)
            if not m:
                break
            start = m.start()
            pin = block(sym, start)
            sym = sym[:start] + sym[start + len(pin):]
    sym = re.sub(r'(\(property "Footprint" )"[^"]*"',
                 r'\1"fingertype:XIAO-ESP32-S3-SMD-BATPTH"', sym)
    return sym


def symbols():
    return {
        "Device:R": lib_symbol(SYMDIR / "Device.kicad_sym", "R"),
        "Device:C": lib_symbol(SYMDIR / "Device.kicad_sym", "C"),
        "Switch:SW_SPDT": lib_symbol(SYMDIR / "Switch.kicad_sym", "SW_SPDT"),
        "Connector_Generic:Conn_01x02": lib_symbol(SYMDIR / "Connector_Generic.kicad_sym",
                                                   "Conn_01x02"),
        "Connector_Generic:Conn_01x06": lib_symbol(SYMDIR / "Connector_Generic.kicad_sym",
                                                   "Conn_01x06"),
        "Transistor_FET:AO3401A": flatten_ao3401a(),
        "fingertype:XIAO-ESP32-S3-SMD-BATPTH": xiao_symbol(),
    }


def pins_of(sym):
    out = {}
    for m in re.finditer(r'\(pin (\w+) \w+\s+\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)'
                         r'(?:(?!\(pin ).)*?\(number "([^"]+)"', sym, re.S):
        out[m.group(5)] = (float(m.group(2)), float(m.group(3)), int(float(m.group(4))))
    return out


def prop_offsets(sym):
    out = {}
    for m in re.finditer(r'\(property "(\w+)" "[^"]*"\s+\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)', sym):
        out.setdefault(m.group(1), (float(m.group(2)), float(m.group(3)), int(float(m.group(4)))))
    return out


def embed(lib_id, sym):
    name = lib_id.split(":", 1)[1]
    head = '(symbol "%s"' % name
    assert sym.startswith(head), lib_id
    return '(symbol "%s"' % lib_id + sym[len(head):]


def font(size=1.27, justify=None, hide=False):
    j = " (justify %s)" % justify if justify else ""
    h = " (hide yes)" if hide else ""
    return "(effects (font (size %s %s))%s%s)" % (size, size, j, h)


# Sheet placement (mm, A4 landscape). Multiples of 2.54 keep pins on grid.
PLACE = {
    "U1": (81.28, 101.6),
    "Q1": (172.72, 71.12),
    "R3": (154.94, 60.96),
    "C2": (139.7, 71.12),
    "R1": (172.72, 116.84),
    "R2": (172.72, 134.62),
    "C1": (187.96, 134.62),
    "SW1": (220.98, 109.22),
    "J1": (248.92, 109.22),
    "J2": (233.68, 60.96),
    "J3": (233.68, 154.94),
}


def main():
    syms = symbols()
    # Project symbol library (only the custom XIAO + flattened AO3401A).
    lib = ['(kicad_symbol_lib', '\t(version 20241209)', '\t(generator "fingertype-gen")',
           '\t(generator_version "9.0")']
    lib.append("\t" + syms["fingertype:XIAO-ESP32-S3-SMD-BATPTH"])
    lib.append("\t" + syms["Transistor_FET:AO3401A"])
    lib.append(")")
    (ROOT / "lib" / "fingertype.kicad_sym").write_text("\n".join(lib) + "\n")

    out = []
    out.append('(kicad_sch\n\t(version 20250114)\n\t(generator "eeschema")\n'
               '\t(generator_version "9.0")\n\t(uuid "%s")\n\t(paper "A4")' % ROOT_UUID)
    out.append('\t(title_block\n\t\t(title "Fingertype XIAO carrier (Scheme B)")\n'
               '\t\t(date "2026-12-05")\n\t\t(rev "1")\n'
               '\t\t(comment 1 "XIAO ESP32-S3 + HLK-ZW111, AO3401A ZW111 power gate, 1S LiPo divider")\n'
               '\t\t(comment 2 "Firmware: e7h4n/fingertype-xiao (D0 VDIV, D1 TOUCH, D2 GATE, D4 TX, D7 RX)")\n'
               '\t)')
    used = sorted({p[0] for p in PARTS.values()})
    out.append("\t(lib_symbols")
    for lib_id in used:
        out.append("\t\t" + embed(lib_id, syms[lib_id]))
    out.append("\t)")

    labels, ncs = [], []
    for ref, (lib_id, value, fp, lcsc, pinmap) in PARTS.items():
        sym = syms[lib_id]
        X, Y = PLACE[ref]
        pins = pins_of(sym)
        offs = prop_offsets(sym)
        props = []
        fields = [("Reference", ref, False), ("Value", value, False),
                  ("Footprint", fp, True), ("Datasheet", "~", True),
                  ("Description", "", True)]
        if lcsc:
            fields.append(("LCSC", lcsc, True))
        for name, val, hide in fields:
            ox, oy, oa = offs.get(name, (0, 0, 0))
            props.append('\t\t(property "%s" "%s"\n\t\t\t(at %.2f %.2f %d)\n\t\t\t%s\n\t\t)'
                         % (name, val, X + ox, Y - oy, oa, font(hide=hide)))
        pin_uuids = "\n".join('\t\t(pin "%s" (uuid "%s"))' % (n, uid(ref, "pin", n))
                              for n in sorted(pins, key=lambda s: (len(s), s)))
        out.append('\t(symbol\n\t\t(lib_id "%s")\n\t\t(at %.2f %.2f 0)\n\t\t(unit 1)\n'
                   '\t\t(exclude_from_sim no)\n\t\t(in_bom %s)\n\t\t(on_board yes)\n\t\t(dnp no)\n'
                   '\t\t(uuid "%s")\n%s\n%s\n\t\t(instances\n\t\t\t(project "%s"\n'
                   '\t\t\t\t(path "/%s" (reference "%s") (unit 1))\n\t\t\t)\n\t\t)\n\t)'
                   % (lib_id, X, Y, "no" if ref in NOT_IN_BOM else "yes", uid(ref), "\n".join(props), pin_uuids, PROJECT,
                      ROOT_UUID, ref))
        for num, (px, py, pa) in pins.items():
            if num not in pinmap:
                raise SystemExit("%s pin %s missing from netlist" % (ref, num))
            x, y = X + px, Y - py
            net = pinmap[num]
            if net is None:
                ncs.append('\t(no_connect (at %.2f %.2f) (uuid "%s"))' % (x, y, uid(ref, "nc", num)))
                continue
            ang = (pa + 180) % 360
            just = {0: "left bottom", 180: "right bottom", 90: "left bottom", 270: "right bottom"}[ang]
            labels.append('\t(label "%s"\n\t\t(at %.2f %.2f %d)\n\t\t(fields_autoplaced yes)\n'
                          '\t\t%s\n\t\t(uuid "%s")\n\t)'
                          % (net, x, y, ang, font(justify=just), uid(ref, "lbl", num)))
        for num in pinmap:
            if num not in pins:
                raise SystemExit("%s netlist pin %s not on symbol" % (ref, num))
    out.extend(labels)
    out.extend(ncs)

    notes = [
        (20.32, 25.4, "Fingertype XIAO carrier v1 - Scheme B low power\n"
         "ZW111 V_TOUCH stays on 3V3 (touch wake in deep sleep).\n"
         "D2 LOW turns Q1 on -> ZW111 VCC; R3 keeps it off while D2 floats."),
        (20.32, 160.02, "Battery: 1S LiPo (603040) -> SW1 -> XIAO VBAT (bottom pad, PTH via-in-pad).\n"
         "VDIV = VBAT/2 into D0 (ADC). 200k+200k draws ~10uA; C1 filters ADC sampling.\n"
         "U1 bottom test pads (JTAG, USB D+/D-, EN, centre pad) are intentionally not used."),
        (190.5, 76.2, "ZW111 pinout (Hi-Link datasheet) / kit wire colour\n" +
         "\n".join("%d %s - %s" % (i + 1, n, c) for i, (n, c) in enumerate(zip(ZW111_PINS, ZW111_WIRE)))),
    ]
    for i, (x, y, t) in enumerate(notes):
        out.append('\t(text "%s"\n\t\t(exclude_from_sim no)\n\t\t(at %.2f %.2f 0)\n\t\t%s\n\t\t(uuid "%s")\n\t)'
                   % (t.replace('"', "'").replace("\n", "\\n"), x, y, font(justify="left top"),
                      uid("note", str(i))))
    out.append('\t(sheet_instances\n\t\t(path "/" (page "1"))\n\t)\n\t(embedded_fonts no)\n)')
    (ROOT / (PROJECT + ".kicad_sch")).write_text("\n".join(out) + "\n")
    print("schematic written")


if __name__ == "__main__":
    main()
