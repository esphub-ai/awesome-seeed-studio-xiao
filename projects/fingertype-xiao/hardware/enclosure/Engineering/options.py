"""Reproduce the retrofit geometry from the dimensions of the supplied meshes."""
import trimesh as tm
from dims import OUT, beam

# Widen the engagement at either end by reducing notch width and depth.
target = OUT / "Keeper-tight.stl"
beam(width=6.20, depth=1.18).val().exportStl(str(target), tolerance=.008, angularTolerance=.07)
keeper = tm.load(target)
assert keeper.is_volume
keeper.apply_translation(-keeper.bounds[0])
keeper.export(target)

# Keep the thinnest ring at the left. Install at most one ring.
rings = []
for x, h in zip((0, 25, 50), (0.20, 0.28, 0.36)):
    ring = tm.creation.annulus(r_min=8.30, r_max=9.36, height=h, sections=256)
    rings.append(ring.apply_translation([x, 0, h / 2]))
tm.util.concatenate(rings).export(OUT / "Shims.stl")
