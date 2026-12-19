"""Export fabrication and review outputs into out/.

- fingertype-xiao-schematic.pdf
- fingertype-xiao-gerbers.zip   (Gerber X2 + Excellon, JLCPCB-ready)
- fingertype-xiao-bom-jlcpcb.csv / fingertype-xiao-cpl-jlcpcb.csv (top-side SMT)
- render-top.png / render-bottom.png / render-iso.png (3D previews)
- reports/ (ERC + DRC JSON)
"""
import csv
import os
import shutil
import subprocess
import sys
import zipfile
from collections import OrderedDict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from netlist import NOT_IN_BOM, PARTS, PROJECT  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "out"
PCB = ROOT / (PROJECT + ".kicad_pcb")
SCH = ROOT / (PROJECT + ".kicad_sch")
# KiCad's 3D library location; override with KICAD9_3DMODEL_DIR.
MODELS = Path(os.environ.get("KICAD9_3DMODEL_DIR", "/usr/share/kicad/3dmodels"))


def run(*args, env=None):
    subprocess.run([str(a) for a in args], check=True, capture_output=True, env=env)


def main():
    if OUT.exists():
        shutil.rmtree(OUT)
    (OUT / "reports").mkdir(parents=True)

    run("kicad-cli", "sch", "export", "pdf", "-o", OUT / (PROJECT + "-schematic.pdf"), SCH)
    run("kicad-cli", "sch", "erc", "--severity-all", "--format", "json",
        "-o", OUT / "reports" / "erc.json", SCH)
    run("kicad-cli", "pcb", "drc", "--schematic-parity", "--severity-all", "--format", "json",
        "-o", OUT / "reports" / "drc.json", PCB)

    gdir = ROOT / "build" / "gerber"
    if gdir.exists():
        shutil.rmtree(gdir)
    gdir.mkdir(parents=True)
    run("kicad-cli", "pcb", "export", "gerbers", "-l",
        "F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts",
        "-o", str(gdir) + "/", PCB)
    run("kicad-cli", "pcb", "export", "drill", "--format", "excellon", "-u", "mm",
        "--excellon-separate-th",
        "-o", str(gdir) + "/", PCB)
    with zipfile.ZipFile(OUT / (PROJECT + "-gerbers.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(gdir.iterdir()):
            z.write(f, f.name)

    # JLCPCB BOM: only parts JLC places (have an LCSC number).
    groups = OrderedDict()
    for ref, (_, value, fp, lcsc, _) in PARTS.items():
        if not lcsc or ref in NOT_IN_BOM:
            continue
        groups.setdefault((value, fp.split(":", 1)[1], lcsc), []).append(ref)
    with open(OUT / (PROJECT + "-bom-jlcpcb.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (value, fp, lcsc), refs in groups.items():
            w.writerow([value, ",".join(sorted(refs)), fp, lcsc])

    # JLCPCB CPL from KiCad's own placement export (same origin as the Gerbers).
    pos = ROOT / "build" / "pos.csv"
    run("kicad-cli", "pcb", "export", "pos", "--side", "front", "--format", "csv",
        "--units", "mm", "-o", pos, PCB)
    placed = {r for refs in groups.values() for r in refs}
    with open(pos) as f, open(OUT / (PROJECT + "-cpl-jlcpcb.csv"), "w", newline="") as g:
        w = csv.writer(g)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for row in csv.DictReader(f):
            if row["Ref"] in placed:
                w.writerow([row["Ref"], row["PosX"] + "mm", row["PosY"] + "mm", "Top",
                            "%g" % float(row["Rot"])])
                placed.discard(row["Ref"])
    if placed:
        raise SystemExit("missing from placement file: %s" % sorted(placed))

    env = dict(os.environ, KICAD9_3DMODEL_DIR=str(MODELS))
    for name, extra in [("render-top", ["--side", "top", "-w", "1200", "-h", "1800"]),
                        ("render-bottom", ["--side", "bottom", "-w", "1200", "-h", "1800"]),
                        ("render-iso", ["--rotate", "-40,0,30", "--perspective", "--zoom", "0.9",
                                        "-w", "1600", "-h", "1400"])]:
        run("kicad-cli", "pcb", "render", "--quality", "high", "--background", "opaque",
            *extra, "-o", OUT / (name + ".png"), PCB, env=env)
    print("\n".join(sorted(str(p.relative_to(ROOT)) for p in OUT.rglob("*") if p.is_file())))


if __name__ == "__main__":
    main()
