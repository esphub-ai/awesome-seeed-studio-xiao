from pathlib import Path
import trimesh as t
import numpy as np
d=Path('../Print')
d.mkdir(exist_ok=True)
for k in ['Tray','Lid','Bridge','Keeper','Replica']:
 m=t.load('results/meshes/'+k+'.stl')
 assert m.is_volume and m.body_count==1
 if k in ['Lid','Replica']:m.apply_transform(t.transformations.rotation_matrix(np.pi,[1,0,0]))
 m.apply_translation(-m.bounds[0])
 if k != "Replica":
  name = "Keeper-R6.1" if k == "Keeper" else k
  m.export(d/(name + ".stl"))
 print(k,m.extents,m.volume)
