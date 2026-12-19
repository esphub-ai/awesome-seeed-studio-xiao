"""Simple VRML block models for parts without a KiCad 3D model.

KiCad VRML units are 0.1 inch (2.54 mm); model axes: X right, Y up (towards
negative footprint y), Z out of the board. Dimensions are approximate and only
meant for previews and enclosure fit checks.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "lib" / "3d"
U = 1 / 2.54


def box(x0, x1, y0, y1, z0, z1, rgb, shininess=0.3):
    """Axis-aligned box from footprint-coordinate mm extents (y down)."""
    cx, cy, cz = (x0 + x1) / 2, -(y0 + y1) / 2, (z0 + z1) / 2
    sx, sy, sz = abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)
    return ("Transform { translation %.4f %.4f %.4f children [ Shape { appearance Appearance "
            "{ material Material { diffuseColor %.2f %.2f %.2f shininess %.2f } } "
            "geometry Box { size %.4f %.4f %.4f } } ] }"
            % (cx * U, cy * U, cz * U, *rgb, shininess, sx * U, sy * U, sz * U))


def write(name, boxes):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / name).write_text("#VRML V2.0 utf8\n" + "\n".join(boxes) + "\n")


PCB_BLUE = (0.10, 0.18, 0.35)
METAL = (0.78, 0.78, 0.80)
BLACK = (0.08, 0.08, 0.08)
WHITE = (0.92, 0.92, 0.90)

# XIAO ESP32-S3 on its own footprint origin (outline x 0..17.78, y -21.02..-0.07)
write("XIAO-ESP32-S3.wrl", [
    box(0.0, 17.78, -21.02, -0.07, 0.0, 1.0, PCB_BLUE),               # module PCB
    box(4.42, 13.36, -22.2, -14.9, 1.0, 4.2, METAL, 0.8),             # USB-C receptacle
    box(2.2, 15.6, -13.6, -1.2, 1.0, 3.2, METAL, 0.8),                # RF shield
    box(14.6, 16.6, -16.3, -14.6, 1.0, 2.2, (0.85, 0.72, 0.35), 0.8),  # U.FL
])

# Shouhan MSK12C02 (datasheet: body 8.0 x 2.8 x 1.4, actuator 1.3 wide, 1.45 out)
write("SW_MSK12C02.wrl", [
    box(-4.0, 4.0, -1.4, 1.4, 0.0, 1.4, METAL, 0.7),                   # cover/body
    box(-1.45, -0.15, 1.4, 2.85, 0.25, 1.25, BLACK),                   # slider
    box(-2.55, -1.95, -2.6, -1.4, 0.0, 0.2, METAL, 0.7),               # pins
    box(0.45, 1.05, -2.6, -1.4, 0.0, 0.2, METAL, 0.7),
    box(1.95, 2.55, -2.6, -1.4, 0.0, 0.2, METAL, 0.7),
])
print("wrote", sorted(p.name for p in OUT.iterdir()))
