"""Run KiCad DRC with schematic parity and summarise the JSON report."""
import json
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
out = ROOT / "build" / "drc.json"
subprocess.run(["kicad-cli", "pcb", "drc", "--schematic-parity", "--severity-all", "--format", "json",
                "-o", str(out), str(ROOT / "fingertype-xiao.kicad_pcb")], check=True, capture_output=True)
d = json.loads(out.read_text())
v = d["violations"]
par = d.get("schematic_parity", [])
unc = d.get("unconnected_items", [])
print("violations", dict(Counter((x["severity"], x["type"]) for x in v)))
print("parity", dict(Counter(x["type"] for x in par)), "unconnected", len(unc))
for x in v + par:
    print(" ", x["severity"], x["type"], "|", x["description"][:80], "|", [i["description"][:70] for i in x["items"]])
if "-u" in sys.argv:
    for x in unc:
        print("  U", [i["description"][:70] for i in x["items"]])
