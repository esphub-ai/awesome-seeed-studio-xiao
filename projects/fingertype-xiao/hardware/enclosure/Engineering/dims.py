# Geometry in mm. Top view: x right, y toward USB-C, z from table.
import cadquery as cq
from cadquery import exporters
from pathlib import Path
import math
OUT=Path('results');OUT.mkdir(exist_ok=True)
L,W,H=60.,39.1,25.
cx,cy=38.8,19.55
aX,aY=4.3,2.65
pcbz=10.2
split=18.2
def box(x,y,z,l,w,h,r=0):
 b=cq.Workplane('XY').box(l,w,h,centered=False).translate((x,y,z))
 return b.edges('|Z').fillet(r) if r else b
def tube(x,y,z,r,h):
 return cq.Workplane('XY').center(x,y).circle(r).extrude(h).translate((0,0,z))
def wall(x,y,z,l,w,h,r,t):
 return box(x,y,z,l,w,h,r).cut(box(x+t,y+t,z-.2,l-t*2,w-t*2,h+.4,max(.18,r-t)))
def usbc(x,y,z,l,w,h,r):
 return box(x,y-w/2,z-h/2,l,w,h).edges('|X').fillet(r)
sx=aX+5.1
access=7.60
sill=11.15
lintel=13.95
joint=.23
ux=aX+9.89
X=-3
posts=[(x,y) for x in (.3,53.7) for y in (6.5,32.6)]
supports=[(x,y) for x in (30.1,42.7) for y in (1.5,35.04)]
def refl(b):
 return b.mirror('XZ',(0,cy,0))
def pair(b):
 return b.union(refl(b))
def original_beam(width=7.0, depth=1.30):
 # axial keeper. rear opening is symmetric
 b=box(cx-12,2.18,14.4,24,W-4.36,5.45,1.6)
 notch=box(cx-width/2,-1,14,width,3.18+depth,6.5,.45)
 b=b.cut(pair(notch)).cut(tube(cx,cy,14,8.25,7))
 # smooth transitions on both faces
 b=b.edges('|Z').fillet(.26)
 return b
def tray():
 b=box(X,0,0,L,W,split,3.8).edges('<Z').fillet(.88)
 b=b.cut(box(X+1.6,1.6,1.4,L-3.2,W-3.2,split+1,2.2))
 for x,y in posts:
  b=b.union(tube(x,y,1,2.8,17.2))
  b=b.union(cq.Workplane("XY").center(x,y).ellipse(2.79,3.5).extrude(14.12).translate((0,0,1.1)))
  b=b.cut(tube(x,y,-1,2.11,15.5)).cut(tube(x,y,14.4,1.15,5))
 # battery side and end fences, keep lead corner open
 for x in (2.04,45.92):
  for y in (10.4,21.1):
   b=b.union(box(x,y,1.1,.86,6.35,4.4,.32))
 # buttresses and battery guides
 for x,y in supports:
  b=b.union(box(x,y,1.1,4.8,2.56,13.3,.34))
 # side latch catches
 for x in (-3.5,55.15):
  b=b.cut(box(x,cy-3.75,9.65,2.4,7.5,2.9).edges('|X').fillet(.35))
 for y in (1.5,W-3.95):
  b=b.union(box(2.91,y,1.2,23.1,2.45,7.2))
  for x in (2.06,25.94):
   b=b.union(box(x,y,1.2,.90,2.45,8.7))
 # board end stops on the tray, clear of bridge
 b=b.union(box(23.52,1.5,8.2,2.21,2.78,1.80))
 b=b.union(box(24.6,1.55,9.7,.92,2.72,2.1))
 b=b.union(box(4.33,1.48,8.2,1.55,.74,2.35))
 for y in (1.4,37.16):
  b=b.union(box(17.4,y,8.2,4.6,.68,3.40))
 b=b.union(box(23.43,1.48,9.75,1.76,.86,1.94))
 # Open entry lets the projecting knob drop in, even at either stop
 b=b.cut(box(sx-access/2,-1,sill,access,3,10).edges('|Y and <Z').fillet(.55))
 # rear opening with cable overmold relief
 b=b.cut(box(ux-5.4,W-3,12.03,10.8,5,9).edges('|Y and <Z').fillet(1.25))
 b=b.cut(box(ux-7.35,W-1.,10.48,14.7,2,9).edges('|Y and <Z').fillet(2.0))
 return b
def bridge():
 # side runners with front opening for soldered cables
 b=box(3.28,2.42,8.4,2.03,34.55,1.6,.27).union(box(23.38,22.3,8.4,2.23,14.67,1.6,.27))
 b=b.union(box(4.11,32.5,8.4,20,4.42,1.6))
 b=b.cut(box(4.35,6.5,8,2.0,5.9,3))
 for x in (3.28,24.57):
  for y in ((3.5,26.8) if x<5 else (26.8,)):
   b=b.union(box(x,y,9.6,.75,8.8,2.24,.17))
 return b
def clip():
 # molded with face shell, ramps on assembly side
 t=cq.Workplane('YZ',origin=(cx-2.7,0,0)).polyline([(2.14,23.55),(2.14,12.38),(3.14,12.38),(4.1,13.51),(4.1,14.2),(3.14,14.2),(3.14,23.55)]).close().extrude(5.4)
 return t
def side():
 # outward hook on the long side
 return cq.Workplane('XZ',origin=(0,cy+3.2,0)).polyline([(-.8,23.55),(-.8,12.28),(-2.02,12.28),(-2.02,11.48),(-.8,10.23),(.4,10.23),(.4,23.55)]).close().extrude(6.4)
def lid():
 b=box(X,0,18.2,L,W,6.8,3.8).edges('>Z').fillet(.9)
 b=b.cut(box(X+1.6,1.6,17.5,L-3.2,W-3.2,5.7,2.2))
 for x,y in posts:
  b=b.union(tube(x,y,18.2,2.8,5.3))
  b=b.cut(tube(x,y,17.8,.83,5.64))
 # switch and USB windows
 b=b.union(box(sx-access/2+joint,0,lintel,access-2*joint,1.6,split+.25-lintel).edges('|Y and <Z').fillet(.25))
 b=b.union(box(ux-5.15,W-1.53,16.99,10.3,1.53,1.4))
 # PCB edge clamps, nominal 0.3 clearance to board top
 for x,y,w,d in [(4,12.95,1.72,2.1),(22.64,8.85,1.93,4.45),(3.77,34.86,1.34,1.86),(23.30,34.86,1.45,1.86)]:
  b=b.union(box(x,y,12.1,w,d,11.39,.23))
 # Edge guides for keeper
 for x in (25.22,51.08):
  b=b.union(box(x,12,16,1.3,15.1,7.5,.48))
 b=b.union(tube(cx,cy,20.11,12.1,3.4))
 b=b.cut(tube(cx,cy,20,10.78,3.2))
 b=b.cut(tube(cx,cy,22,9.71,4))
 b=b.cut(cq.Solid.makeCone(9.71,10.01,.31,cq.Vector(cx,cy,24.7)))
 b=b.union(pair(clip()))
 b=b.union(side()).union(side().mirror('YZ',(27,0,0)))
 # feed a radius into root
 for y in [2.14,3.14,W-2.14,W-3.14]:
  b=b.edges(cq.selectors.NearestToPointSelector((cx,y,23.2))).fillet(.43)
 for x in (-.8,.4,54.8,53.6):
  b=b.edges(cq.selectors.NearestToPointSelector((x,cy,23.2))).fillet(.43)
 return b
def gauge():
 return tube(cx,cy,20.11,12.1,4.89).cut(tube(cx,cy,19.7,10.78,3.5)).cut(tube(cx,cy,22.,9.71,5))
def testfit(b):
 return b.intersect(box(24.8,-.1,8,28,39.3,18))
def dummy():
 # sacrificial fingerprint-shaped test plug
 return tube(cx,cy,20.2,9.425,2.34).union(tube(cx,cy,22.52,10.475,.68)).union(tube(cx,cy,23.19,9.46,2.01))

RELIEF=0.65
def beam(width=7.0, depth=1.30):
 return original_beam(width, depth).cut(tube(cx,cy,19.85-RELIEF,11.2,RELIEF+1))
