"""Nominal geometry for checking fit, mm. +Z points toward the finger.
Rim upper face is datum 0 in standalone STEP, 23.2 in R6.3.
Values below the first section are estimates and can be adjusted."""
from dims import *
import trimesh as tm
OD, FRONT, BACK=20.95,18.92,18.85
FRONT_H,BACK_H=2.,2.32
# Estimates from images, not vendor dimensions
FLANGE=1.30
LUG_R=1.30
LUG_ORBIT=9.05
ANGLE=14.
OFFSET=2.90
SEAT=23.2
rear=SEAT-FLANGE-BACK_H
wireZ=rear-3.25
def spun(q):return q.rotate((0,0,0),(0,0,1),ANGLE).translate((cx,cy,0))
def module():
 b=tube(0,0,SEAT-FLANGE,OD/2,FLANGE).edges().fillet(.055)
 b=b.union(tube(0,0,SEAT-.02,FRONT/2,FRONT_H+.02).edges('>Z').fillet(.09))
 bottom=tube(0,0,rear,BACK/2,BACK_H+.015)
 for angle in (85,205,325):
  a=math.radians(angle)
  bottom=bottom.union(tube(LUG_ORBIT*math.cos(a),LUG_ORBIT*math.sin(a),rear,LUG_R,BACK_H+.015))
 bottom=bottom.edges('|Z').fillet(.20).edges('<Z').fillet(.045)
 b=b.union(bottom)
 # sensor window and thin black surround
 rim=tube(0,0,SEAT+FRONT_H,8.68,.115).cut(tube(0,0,SEAT+FRONT_H-.1,6.38,.32))
 face=tube(0,0,SEAT+FRONT_H,6.36,.102)
 # rear connector. Block and plug are simplified mechanical envelopes
 sock=box(-4.35,-OFFSET-1.82,rear-1.23,8.7,3.64,1.23,.18)
 plug=box(-3.33,-OFFSET-1.55,wireZ,6.66,3.10,2.02,.17)
 for sign in (-1,1):
  plug=plug.union(box(3.29*sign-.24,-OFFSET-1.28,wireZ+.24,.48,2.56,1.78,.09))
 for j in range(6):
  plug=plug.cut(tube(2.5-j,-OFFSET,wireZ-.01,.454,.33))
 return {k:spun(m) for k,m in [('Body',b),('Bezel',rim),('Touch',face),('Socket',sock),('Plug',plug)]}
colors=dict(Body='efece3',Bezel='202127',Touch='292b32',Socket='b8a987',Plug='f4f0e9',Keeper='e7a24c',Pad='4d8c83',Lid='eeeae1',Tray='405055',Bridge='699691')
def assembly(name,items,origin=(0,0,0)):
 a=cq.Assembly(name=name)
 for k,m in items.items():a.add(m.translate(tuple(-v for v in origin)),name=k,color=cq.Color('#'+colors[k]))
 a.export(str(OUT/(name+'.step')))
def exportmesh(k,m):
 assert m.val().isValid() and m.solids().size()==1,k
 filename=OUT/'meshes'/(k+'.stl')
 m.val().exportStl(str(filename),tolerance=.008,angularTolerance=.07)
 v=tm.load(filename)
 print(k,v.is_volume,v.bounds.round(3).ravel(),flush=True)
 assert v.is_volume
 return v
if __name__=='__main__':
 (OUT/'meshes').mkdir(exist_ok=True)
 mod=module()
 assembly('Fingerprint',mod,(cx,cy,SEAT))
 shell={'Keeper':beam(),'Lid':lid(),'Tray':tray(),'Bridge':bridge()}
 pad=tube(cx,cy,19.85-RELIEF,9.36,rear-(19.85-RELIEF)).cut(tube(cx,cy,18,8.30,3))
 for k,m in {**mod,'Pad':pad,**shell,'Old':original_beam()}.items():
  v=exportmesh(k,m)
  if k=='Keeper':
   v.apply_translation(-v.bounds[0]);v.export(OUT/'Keeper-R6.1.stl')
 assembly('R6.3-Fit',{**shell,**mod,'Pad':pad})
 # Separate, single-piece non-functional fit replica
 dummy=mod['Body'].union(mod['Socket']).union(mod['Plug']).union(tube(cx,cy,SEAT+FRONT_H-.01,8.68,.125))
 v=exportmesh('Replica',dummy)
 v.apply_transform(tm.transformations.rotation_matrix(math.pi,[1,0,0]));v.apply_translation(-v.bounds[0]);v.export(OUT/'Replica.stl')
