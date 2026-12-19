from verify import *
from scipy.interpolate import CubicSpline
import os
def tube(p,r):
 p=np.array(p)
 d=np.gradient(p,axis=0);d/=np.maximum(1e-8,np.linalg.norm(d,axis=1)[:,None])
 u=np.cross(d,[0,0,1]);u[np.linalg.norm(u,axis=1)<.025]=[1,0,0]
 u/=np.linalg.norm(u,axis=1)[:,None];v=np.cross(d,u)
 n=16;ang=np.arange(n)*2*np.pi/n
 normals=(u[:,None,:]*np.cos(ang)[None,:,None]+v[:,None,:]*np.sin(ang)[None,:,None]).reshape(-1,3)
 xyz=normals*r+np.repeat(p,n,axis=0)
 i=np.arange((len(p)-1)*n);j=i//n*n+(i+1)%n
 return t.Trimesh(xyz,np.vstack([np.c_[i,j,i+n],np.c_[j,j+n,i+n]]),process=False)
def smooth(ps):
 ps=np.array(ps);d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(ps,axis=0),axis=1))]
 return CubicSpline(d,ps)(np.linspace(0,d[-1],250))
reference=np.load('paths.npz')
def path(i):return reference[str(i)]
def power(i):
 x=5.8+i*2.54
 return smooth([[44.6,31.86-i*1.74,5.32],[46.18,32.6-i*1.74,6.1],[46.32,32.-i*1.76,7.4],[43.2,31.81-i*1.55,8.11],[36,31.3-i*1.57,8.33],[31.4,26.6-i*2.2,8.22],[26.5,21.55-i*1.99,8.35],[21.,19.45-i*1.8,8.4],[12,18.9-i*1.72,8.45],[8+i*1.75,17.55-i*1.86,8.4],[x+.52,14.88-i*1.61,8.42],[x+.22,11.05,8.53],[x,9.25,9.63]])
def coax():
 return smooth([[7.35,17.35,14.99],[7.15,14.35,15.27],[7.38,9.3,15.44],[10.85,6.2,15.64],[16.1,6.64,15.67],[19.42,11.36,15.74],[19.65,17.74,17.61],[16.54,20.88,20.02],[12.23,20.1,21.84],[9.6,19.18,22.13]])
cols=['f4f0de','20539d','169777','eba72b','181a1c','c32819']
objs={}
def put(n,m,c,stage):objs[n]=(m,c,stage)
for n,color,stage in [('Tray','3e5054',0),('Lid','e9e4d9',5),('Bridge','568282',2),('Keeper','e6a443',4),('LiPo','bfc9cd',1),('pcm','db942d',1),('PCB','0d705a',3),('XIAO','171b1e',3),('sw','583b31',3),('knob','efede5',3),('USB','a9b1ba',3),('shield','bdc4c6',3),('UFL','d19648',3),('fpc','242d2f',5),('feed','aa793c',5)]:put(n,parts[n],color,stage)
put('socket',box(10.3,37.94,13.15,7.85,.052,2.50),'151a1c',3)
put('insert',box(10.86,37.965,14.1,6.6,.08,.55),'656966',3)
for x in (5.2,41.4):put('tape'+str(x),box(x-.9,5.55,7.15,1.8,27.7,.048),'d29635',1)
for i in range(7):
 for x in (5.75,22.6):
  put('tin'+str((i,x)),box(x-1.,32.78-2.54*i,11.86,2.,1.67,.95),'a6adb2',3)
  put('post'+str((i,x)),cyl(x,33.62-2.54*i,12.805,.53,.1),'c4a354',3)
for x in [7.25,21.1]:
 put('button'+str(x),box(x-1.16,33.97,12.8,2.3,2.6,.6),'8c9696',3)
 put('key'+str(x),cyl(x,35.2,13.4,.72,.37),'272c30',3)
for idx,(x,y) in enumerate([(7.5,14.85),(7.5,13.25),(7.5,11.65),(16.9,15),(18.3,12.45),(14.9,12.05)]):
 put('chip'+str(idx),box(x-.8,y-.45,11.81,1.6,.9,.61),'1b2024' if idx not in [2,4] else 'b29772',3)
for i in range(6):
 put('wire'+str(i),tube(path(i),.435),cols[i],3)
 put('p'+str(i),box(16.4+i,5.65,11.8,.57,1.55,.05),'b5bfc2',3)
for i in range(2):
 put('batterywire'+str(i),tube(power(i),.55),['b92c21','1c2427'][i],1)
 put('solder'+str(i),cyl(5.8+2.54*i,9.25,11.78,.88,.27),'c4ad8a',3)
put('coax',tube(coax(),.49),'171a1d',3)
for x in (.3,53.7):
 for y in (6.5,32.6):
  put('Screw'+str((x,y)),cyl(x,y,13.1,1.89,1.4)+cyl(x,y,14.5,.816,8),'879191',0)
for n,c in [('Body','eeebe1'),('Bezel','1a1b21'),('Touch','282c33'),('Plug','fffdf0'),('Socket','bba983'),('Pad','538578')]:put(n,parts[n],c,4)
