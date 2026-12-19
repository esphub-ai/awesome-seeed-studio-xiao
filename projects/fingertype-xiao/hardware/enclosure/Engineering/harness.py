from visual import *
from scipy.spatial import cKDTree
wires=[(path(i),.435) for i in range(6)]+[(power(i),.55) for i in range(2)]+[(coax(),.49)]
for i,(p,r) in enumerate(wires):
 print('path',i,round(np.linalg.norm(np.diff(p,axis=0),axis=1).sum(),1),p.max(axis=0).round(1),p.min(axis=0).round(1))
 for j in range(i):
  q,r2=wires[j]
  if (d:=cKDTree(q).query(p)[0]).min()<r+r2:print('pair',i,j,d.min().round(2),p[d.argmin()].round(2))
 for k,o in parts.items():
  if k in ('Plug','Old','Replica','feed','UFL','pcm') or k.startswith('pad'):continue
  if np.min(np.minimum(p.max(0),o.bounds[1])-np.maximum(p.min(0),o.bounds[0]))<-r:continue
  dis=-t.proximity.signed_distance(o,p[::3])
  if dis.min()<r:print(k,dis.min().round(2),p[::3][dis.argmin()].round(2))
