"""Build the Fingertype XIAO carrier PCB from netlist.py (KiCad 9 pcbnew API).

Everything is deterministic: outline, placement, nets (read back from the
schematic's own netlist export), hand-planned routes, GND pours, keepout and
silkscreen. Run gen_sch.py first, then this script, then drc.py.

Board coordinates below are millimetres from the top-left corner of the board
(x to the right, y down). The XIAO's USB-C end sits on the top edge.
"""
import json
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import pcbnew
from pcbnew import FromMM, VECTOR2I

sys.path.insert(0, str(Path(__file__).parent))
from netlist import PARTS, POWER_NETS, PROJECT  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SYSFP = Path("/usr/share/kicad/footprints")
LOCALFP = ROOT / "lib" / "fingertype.pretty"
OX, OY = 100.0, 80.0          # board origin on the sheet (mm)
W, H = 20.0, 34.2             # board size (mm)
R_CORNER = 1.0


def P(x, y):
    return VECTOR2I(FromMM(OX + x), FromMM(OY + y))


# ref: (x, y, rotation_deg, side)
PLACE = {
    "U1": (1.0, 21.1, 0, "F"),      # XIAO, USB-C end flush with the top edge
    # Battery divider column, left
    "R1": (3.2, 22.0, 180, "F"),    # VBAT (right) - VDIV (left)
    "R2": (3.2, 23.6, 0, "F"),      # VDIV (left) - GND (right)
    "C1": (3.15, 25.2, 0, "F"),     # VDIV (left) - GND (right)
    "J1": (1.5, 27.6, 0, "F"),      # battery wire pads: + left, - right
    "SW1": (5.1, 32.2, 0, "F"),     # slider overhangs the bottom edge
    # ZW111 power gate, right
    "R3": (12.6, 21.85, 0, "F"),    # 3V3 (left) - gate (right)
    "Q1": (14.0, 24.4, 0, "F"),
    "C2": (10.6, 24.8, 90, "F"),    # 3V3 (bottom) - GND (top)
    "J2": (14.7, 30.8, 0, "F"),     # SH1.0 6P, cable enters from the bottom edge
    "J3": (13.2, 31.6, 0, "B"),     # ZW111 wire pads on the back, behind J2
}

LOCAL_MODELS = {"SW1": "SW_MSK12C02.wrl"}

SIG_W, PWR_W = 0.3, 0.4
VIA_SIG = (0.6, 0.3)
VIA_PWR = (0.7, 0.35)

# Hand-planned routes: (net, layer, width, [points]). Points are board mm.
# Left-side XIAO signals drop to B.Cu next to their pad and run down the left
# edge, then east under the module; 3V3/TX run on F.Cu down the right side.
ROUTES = [
    # D0 / VDIV
    ("VDIV", "F", SIG_W, [(1.83, 2.98), (3.75, 2.98)]),
    ("VDIV", "B", SIG_W, [(3.75, 2.98), (0.8, 2.98), (0.8, 23.6)]),
    ("VDIV", "F", SIG_W, [(0.8, 23.6), (2.375, 23.6)]),
    ("VDIV", "F", SIG_W, [(2.375, 22.0), (2.375, 23.6), (2.375, 25.2)]),
    # D1 / TOUCH_OUT
    ("ZW_TOUCH", "F", SIG_W, [(1.83, 5.52), (3.75, 5.52)]),
    ("ZW_TOUCH", "B", SIG_W, [(3.75, 5.52), (1.4, 5.52), (1.4, 18.2), (13.2, 18.2), (13.2, 27.2)]),
    ("ZW_TOUCH", "F", SIG_W, [(13.2, 27.2), (13.2, 28.8)]),
    ("ZW_TOUCH", "B", SIG_W, [(13.2, 27.2), (13.2, 27.6), (10.2, 30.6), (10.2, 31.6)]),
    # D2 / ZW111 power gate
    ("ZW_PWR_EN", "F", SIG_W, [(1.83, 8.06), (3.75, 7.3)]),
    ("ZW_PWR_EN", "B", SIG_W, [(3.75, 7.3), (2.0, 7.3), (2.0, 17.6), (14.4, 17.6), (14.4, 22.6)]),
    ("ZW_PWR_EN", "F", SIG_W, [(14.4, 22.6), (13.425, 22.6)]),
    ("ZW_PWR_EN", "F", SIG_W, [(13.425, 21.85), (13.425, 22.6), (13.425, 23.45)]),
    # D4 / UART TX -> ZW111 RX
    ("ZW_RX", "F", SIG_W, [(1.83, 13.14), (3.75, 13.14)]),
    ("ZW_RX", "B", SIG_W, [(3.75, 13.14), (2.6, 13.14), (2.6, 17.0), (16.2, 17.0), (16.2, 27.2)]),
    ("ZW_RX", "B", SIG_W, [(16.2, 27.2), (16.2, 31.6)]),
    ("ZW_RX", "F", SIG_W, [(16.2, 27.2), (16.2, 28.8)]),
    # D7 / UART RX <- ZW111 TX
    ("ZW_TX", "F", SIG_W, [(18.0, 18.22), (18.0, 19.6), (17.3, 20.3), (17.3, 24.2), (15.2, 26.3)]),
    ("ZW_TX", "F", SIG_W, [(15.2, 26.3), (15.2, 28.8)]),
    ("ZW_TX", "B", SIG_W, [(15.2, 26.3), (15.2, 28.6), (14.2, 29.6), (14.2, 31.6)]),
    # 3V3 from the XIAO regulator
    ("+3V3", "F", PWR_W, [(18.0, 8.06), (13.4, 8.06), (13.4, 19.6), (11.6, 21.4), (11.6, 21.85),
                          (11.6, 25.35), (11.6, 25.575), (11.6, 25.8), (12.2, 26.4)]),
    ("+3V3", "F", PWR_W, [(12.2, 26.4), (12.2, 28.8)]),
    ("+3V3", "F", PWR_W, [(11.6, 21.85), (11.775, 21.85)]),
    ("+3V3", "F", PWR_W, [(11.6, 25.35), (13.06, 25.35)]),
    ("+3V3", "F", PWR_W, [(10.6, 25.575), (11.6, 25.575)]),
    ("+3V3", "B", PWR_W, [(12.2, 26.4), (8.2, 30.4), (8.2, 31.6)]),
    # Switched ZW111 VCC
    ("ZW_VCC", "F", PWR_W, [(14.94, 24.4), (14.94, 25.56), (14.2, 26.3)]),
    ("ZW_VCC", "F", PWR_W, [(14.2, 26.3), (14.2, 28.8)]),
    ("ZW_VCC", "B", PWR_W, [(14.2, 26.3), (14.2, 27.9), (12.2, 29.9), (12.2, 31.6)]),
    # Battery
    ("VBAT", "F", PWR_W, [(5.44, 10.22), (5.44, 22.0), (5.44, 29.0), (5.85, 29.41), (5.85, 30.25)]),
    ("VBAT", "F", PWR_W, [(4.025, 22.0), (5.44, 22.0)]),
    ("BAT_RAW", "F", PWR_W, [(1.5, 27.6), (2.85, 28.95), (2.85, 30.25)]),
    # GND ties (the pours do the rest)
    ("GND", "F", PWR_W, [(4.025, 23.6), (3.925, 25.2), (4.04, 27.6)]),
    ("GND", "F", PWR_W, [(10.6, 24.025), (10.6, 22.9)]),
    ("GND", "F", PWR_W, [(18.0, 5.52), (15.6, 5.52)]),
    ("GND", "F", PWR_W, [(17.2, 28.8), (17.2, 27.2)]),
]

# (net, x, y): layer-change vias of the routes above, then GND stitching.
VIAS = [
    ("VDIV", 3.75, 2.98), ("VDIV", 0.8, 23.6),
    ("ZW_TOUCH", 3.75, 5.52), ("ZW_TOUCH", 13.2, 27.2),
    ("ZW_PWR_EN", 3.75, 7.3), ("ZW_PWR_EN", 14.4, 22.6),
    ("ZW_RX", 3.75, 13.14), ("ZW_RX", 16.2, 27.2),
    ("ZW_TX", 15.2, 26.3),
    ("+3V3", 12.2, 26.4),
    ("ZW_VCC", 14.2, 26.3),
    ("GND", 10.6, 22.9), ("GND", 15.6, 5.52), ("GND", 17.2, 27.2),
    ("GND", 5.8, 4.0), ("GND", 4.4, 15.6), ("GND", 9.5, 15.6), ("GND", 15.3, 12.0),
    ("GND", 8.0, 20.2), ("GND", 7.5, 23.0), ("GND", 18.8, 22.6),
]


def schematic_nets():
    """(ref, pin) -> net name, read from the schematic's own netlist export.

    Using KiCad's names ("/VDIV", "unconnected-(U1-D3-Pad4)") keeps the board
    in exact schematic parity; netlist.py is cross-checked against it.
    """
    out = ROOT / "build" / (PROJECT + ".net.xml")
    subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadxml",
                    "-o", str(out), str(ROOT / (PROJECT + ".kicad_sch"))],
                   check=True, capture_output=True)
    pads = {}
    for net in ET.parse(out).getroot().find("nets"):
        for node in net.findall("node"):
            pads[(node.get("ref"), node.get("pin"))] = net.get("name")
    for ref, (_, _, _, _, pinmap) in PARTS.items():
        for pin, want in pinmap.items():
            got = pads.get((ref, pin))
            ok = got == "/" + want if want else (got or "").startswith("unconnected-")
            if not ok:
                raise SystemExit("schematic/netlist mismatch %s.%s: %r vs %r" % (ref, pin, got, want))
    return pads


def fp_text(fp, s, x, y, layer, size=0.8):
    t = pcbnew.PCB_TEXT(fp)
    t.SetText(s)
    t.SetLayer(layer)
    t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size)))
    t.SetTextThickness(FromMM(size * 0.15))
    t.SetPosition(VECTOR2I(FromMM(x), FromMM(y)))
    fp.Add(t)


def fp_rect(fp, layer, x0, y0, x1, y1, width=0.05):
    r = pcbnew.PCB_SHAPE(fp, pcbnew.SHAPE_T_RECT)
    r.SetLayer(layer)
    r.SetStart(VECTOR2I(FromMM(x0), FromMM(y0)))
    r.SetEnd(VECTOR2I(FromMM(x1), FromMM(y1)))
    r.SetWidth(FromMM(width))
    fp.Add(r)


def new_fp(name, attrs):
    fp = pcbnew.FOOTPRINT(None)
    fp.SetFPID(pcbnew.LIB_ID("fingertype", name))
    fp.SetAttributes(attrs)
    fp.Reference().SetText("J**")
    fp.Reference().SetLayer(pcbnew.F_Fab)
    fp.Value().SetText(name)
    fp.Value().SetLayer(pcbnew.F_Fab)
    return fp


def make_wirepad_footprint():
    """6 SMD wire pads, 2.0 mm pitch, labelled with the ZW111 kit wire colours.

    Pin 1 is on the +x side here so that, once the footprint is flipped to the
    back, the pin order left-to-right on the board matches J2 (pin 1 left).
    """
    name = "ZW111_WirePads_1x06_P2.0mm"
    fp = new_fp(name, pcbnew.FP_SMD | pcbnew.FP_EXCLUDE_FROM_POS_FILES | pcbnew.FP_EXCLUDE_FROM_BOM)
    fp.Reference().SetPosition(VECTOR2I(0, FromMM(-2.0)))
    colours = ["W", "B", "G", "Y", "K", "R"]
    for i in range(6):
        x = 5.0 - 2.0 * i
        pad = pcbnew.PAD(fp)
        pad.SetNumber(str(i + 1))
        pad.SetAttribute(pcbnew.PAD_ATTRIB_SMD)
        pad.SetShape(pcbnew.PAD_SHAPE_ROUNDRECT)
        pad.SetRoundRectRadiusRatio(0.2)
        pad.SetSize(VECTOR2I(FromMM(1.3), FromMM(2.4)))
        ls = pcbnew.LSET()
        ls.AddLayer(pcbnew.F_Cu)
        ls.AddLayer(pcbnew.F_Mask)
        pad.SetLayerSet(ls)
        pad.SetPosition(VECTOR2I(FromMM(x), 0))
        fp.Add(pad)
        fp_text(fp, colours[i], x, 1.9, pcbnew.F_SilkS)
    fp_rect(fp, pcbnew.F_CrtYd, -6.0, -1.5, 6.0, 2.5)
    fp_rect(fp, pcbnew.F_Fab, -5.9, -1.4, 5.9, 1.4, 0.1)
    pcbnew.FootprintSave(str(LOCALFP), fp)


def make_battery_footprint():
    """Two plated holes for the LiPo leads (or a 2.54/2.5 mm header)."""
    name = "BAT_Pads_1x02_P2.54mm"
    fp = new_fp(name, pcbnew.FP_THROUGH_HOLE | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
    fp.Reference().SetPosition(VECTOR2I(FromMM(1.27), FromMM(-1.6)))
    for i in range(2):
        pad = pcbnew.PAD(fp)
        pad.SetNumber(str(i + 1))
        pad.SetAttribute(pcbnew.PAD_ATTRIB_PTH)
        pad.SetShape(pcbnew.PAD_SHAPE_ROUNDRECT if i == 0 else pcbnew.PAD_SHAPE_CIRCLE)
        pad.SetRoundRectRadiusRatio(0.25)
        pad.SetSize(VECTOR2I(FromMM(1.7), FromMM(1.7)))
        pad.SetDrillSize(VECTOR2I(FromMM(1.0), FromMM(1.0)))
        pad.SetLayerSet(pcbnew.PAD.PTHMask())
        pad.SetPosition(VECTOR2I(FromMM(2.54 * i), 0))
        fp.Add(pad)
    fp_rect(fp, pcbnew.F_CrtYd, -1.1, -1.1, 3.64, 1.1)
    fp_rect(fp, pcbnew.F_Fab, -1.0, -1.0, 3.54, 1.0, 0.1)
    pcbnew.FootprintSave(str(LOCALFP), fp)


def load_fp(fpid):
    lib, name = fpid.split(":", 1)
    path = LOCALFP if lib == "fingertype" else SYSFP / (lib + ".pretty")
    fp = pcbnew.FootprintLoad(str(path), name)
    if fp is None:
        raise SystemExit("footprint not found: " + fpid)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    return fp


def outline(board):
    def seg(a, b):
        s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_SEGMENT)
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(FromMM(0.1))
        s.SetStart(P(*a))
        s.SetEnd(P(*b))
        board.Add(s)

    def arc(c, start, end):
        s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_ARC)
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(FromMM(0.1))
        s.SetCenter(P(*c))
        s.SetStart(P(*start))
        s.SetEnd(P(*end))
        board.Add(s)

    r = R_CORNER
    seg((r, 0), (W - r, 0))
    seg((W, r), (W, H - r))
    seg((W - r, H), (r, H))
    seg((0, H - r), (0, r))
    arc((W - r, r), (W - r, 0), (W, r))
    arc((W - r, H - r), (W, H - r), (W - r, H))
    arc((r, H - r), (r, H), (0, H - r))
    arc((r, r), (0, r), (r, 0))


def set_rect(zone, x0, y0, x1, y1):
    # Write into the zone's own outline: ZONE::SetOutline() takes ownership of
    # its argument, which double-frees a Python-owned SHAPE_POLY_SET.
    sp = zone.Outline()
    sp.RemoveAllContours()
    sp.NewOutline()
    for x, y in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]:
        sp.Append(FromMM(OX + x), FromMM(OY + y))


def gnd_zone(board, layer, net):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(net)
    set_rect(z, 0, 0, W, H)
    z.SetLocalClearance(FromMM(0.25))
    z.SetMinThickness(FromMM(0.25))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(FromMM(0.3))
    z.SetThermalReliefSpokeWidth(FromMM(0.4))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    z.SetAssignedPriority(0)
    z.SetZoneName("GND_" + board.GetLayerName(layer))
    board.Add(z)


def keepout(board, x0, y0, x1, y1, name):
    """No top copper or vias under the XIAO's exposed bottom test pads."""
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True)
    ls = pcbnew.LSET()
    ls.AddLayer(pcbnew.F_Cu)
    z.SetLayerSet(ls)
    z.SetDoNotAllowTracks(True)
    z.SetDoNotAllowVias(True)
    z.SetDoNotAllowCopperPour(True)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    set_rect(z, x0, y0, x1, y1)
    z.SetZoneName(name)
    board.Add(z)


def text(board, s, x, y, layer, size=0.8, angle=0, bold=False):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetLayer(layer)
    t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size)))
    t.SetTextThickness(FromMM(size * (0.18 if bold else 0.15)))
    t.SetPosition(P(x, y))
    if angle:
        t.SetTextAngleDegrees(angle)
    if layer in (pcbnew.B_SilkS, pcbnew.B_Fab):
        t.SetMirrored(True)
    board.Add(t)


def add_track(board, net, layer, width, pts):
    lid = pcbnew.F_Cu if layer == "F" else pcbnew.B_Cu
    for a, b in zip(pts, pts[1:]):
        if a == b:
            continue
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(P(*a))
        t.SetEnd(P(*b))
        t.SetLayer(lid)
        t.SetWidth(FromMM(width))
        t.SetNet(net)
        board.Add(t)


def add_via(board, net, x, y, size):
    v = pcbnew.PCB_VIA(board)
    v.SetViaType(pcbnew.VIATYPE_THROUGH)
    v.SetPosition(P(x, y))
    v.SetWidth(FromMM(size[0]))
    v.SetDrill(FromMM(size[1]))
    v.SetNet(net)
    board.Add(v)


def sync_project_netclasses():
    """KiCad 9 reads net classes from the .kicad_pro; keep its patterns exact."""
    pro = ROOT / (PROJECT + ".kicad_pro")
    d = json.loads(pro.read_text())
    d["net_settings"]["netclass_patterns"] = [
        {"netclass": "Power", "pattern": "/" + n} for n in sorted(POWER_NETS)]
    pro.write_text(json.dumps(d, indent=2) + "\n")


def main():
    LOCALFP.mkdir(parents=True, exist_ok=True)
    make_wirepad_footprint()
    make_battery_footprint()

    pcb_path = ROOT / (PROJECT + ".kicad_pcb")
    board = pcbnew.NewBoard(str(pcb_path))
    board.SetCopperLayerCount(2)

    ds = board.GetDesignSettings()
    ds.m_MinClearance = FromMM(0.15)
    ds.m_TrackMinWidth = FromMM(0.15)
    ds.m_CopperEdgeClearance = FromMM(0.3)
    ds.m_HoleClearance = FromMM(0.25)
    ns = ds.m_NetSettings
    dflt = ns.GetDefaultNetclass()
    dflt.SetClearance(FromMM(0.2))
    dflt.SetTrackWidth(FromMM(SIG_W))
    dflt.SetViaDiameter(FromMM(VIA_SIG[0]))
    dflt.SetViaDrill(FromMM(VIA_SIG[1]))
    power = pcbnew.NETCLASS("Power")
    power.SetClearance(FromMM(0.2))
    power.SetTrackWidth(FromMM(PWR_W))
    power.SetViaDiameter(FromMM(VIA_PWR[0]))
    power.SetViaDrill(FromMM(VIA_PWR[1]))
    ns.SetNetclass("Power", power)
    for n in sorted(POWER_NETS):
        ns.SetNetclassPatternAssignment("/" + n, "Power")

    sch = schematic_nets()
    nets = {}
    for name in sorted(set(sch.values())):
        ni = pcbnew.NETINFO_ITEM(board, name)
        board.Add(ni)
        nets[name] = ni

    outline(board)

    for ref, (lib_id, value, fpid, lcsc, pinmap) in PARTS.items():
        fp = load_fp(fpid)
        fp.SetReference(ref)
        fp.SetValue(value)
        x, y, rot, side = PLACE[ref]
        if ref in LOCAL_MODELS:
            # KiCad ships no 3D model for this part; use our block model.
            fp.Models().clear()
            m = pcbnew.FP_3DMODEL()
            m.m_Filename = "${KIPRJMOD}/lib/3d/" + LOCAL_MODELS[ref]
            fp.Models().push_back(m)
        fp.SetPosition(P(x, y))
        if rot:
            fp.SetOrientationDegrees(rot)
        board.Add(fp)
        if side == "B":
            fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
        for pad in fp.Pads():
            net = sch.get((ref, pad.GetNumber()))
            if net:
                pad.SetNet(nets[net])
        # Too dense for legible refdes on silk; keep them on the Fab layers.
        fp.Reference().SetLayer(pcbnew.B_Fab if side == "B" else pcbnew.F_Fab)

    for net, layer, width, pts in ROUTES:
        add_track(board, nets["/" + net], layer, width, pts)
    for net, x, y in VIAS:
        add_via(board, nets["/" + net], x, y,
                VIA_PWR if net in POWER_NETS and net != "GND" else VIA_SIG)

    gnd_zone(board, pcbnew.F_Cu, nets["/GND"])
    gnd_zone(board, pcbnew.B_Cu, nets["/GND"])
    # U1 bottom test pads (JTAG/USB/EN) and centre pad sit here: keep F.Cu away.
    keepout(board, 7.3, 0.8, 12.6, 14.2, "XIAO_BOTTOM_PADS")

    # Back silkscreen
    text(board, "Fingertype XIAO v1", W / 2, 14.7, pcbnew.B_SilkS, 1.0, bold=True)
    text(board, "XIAO S3 + ZW111", W / 2, 16.3, pcbnew.B_SilkS, 0.8)
    text(board, "GND", 8.6, 8.31, pcbnew.B_SilkS, 0.8)
    text(board, "BAT+", 8.9, 10.22, pcbnew.B_SilkS, 0.8)
    text(board, "+", 1.5, 29.15, pcbnew.B_SilkS, 1.0, bold=True)
    text(board, "-", 4.04, 29.15, pcbnew.B_SilkS, 1.0, bold=True)
    # Front silkscreen
    text(board, "+", 1.5, 29.15, pcbnew.F_SilkS, 1.0, bold=True)
    text(board, "-", 4.04, 29.15, pcbnew.F_SilkS, 1.0, bold=True)
    text(board, "PWR", 8.6, 29.0, pcbnew.F_SilkS, 0.8)
    text(board, "1", 11.3, 27.6, pcbnew.F_SilkS, 0.8)

    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(str(pcb_path), board)
    sync_project_netclasses()
    print("saved", pcb_path.name)


if __name__ == "__main__":
    (ROOT / "build").mkdir(exist_ok=True)
    main()
