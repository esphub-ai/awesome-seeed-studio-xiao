import numpy as np, math, trimesh as t, itertools
from pathlib import Path
def box(x,y,z,w,d,h):
 return t.creation.box([w,d,h]).apply_translation([x+w/2,y+d/2,z+h/2])
def cyl(x,y,z,r,h):
 return t.creation.cylinder(r,h,sections=144).apply_translation([x,y,z+h/2])
def move(m,x,y,z,angle=0):
 return m.copy().apply_transform(t.transformations.rotation_matrix(angle,[0,0,1])).apply_translation([x,y,z])
shell=['Tray','Lid','Bridge','Keeper']
parts={p.stem:t.load(p) for p in Path('results/meshes').glob('*.stl')}
board=['PCB', 'XIAO', 'shield', 'USB', 'sw', 'UFL', 'pad1', 'pad2', 'pad3', 'pad4', 'pad5', 'pad6', 'knob']
parts.update({p.stem:t.load(p) for p in Path('electronics').glob('*.stl')})
