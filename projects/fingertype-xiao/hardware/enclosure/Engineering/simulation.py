from verify import *
import manifold3d as mf
def volume(m):
 return mf.Manifold(mf.Mesh(np.array(m.vertices,dtype='f4'),np.array(m.faces,dtype='u4')))
sol={k:volume(v) for k,v in parts.items()}
def check(tag,fix,moving,positions):
 total=0; cnt=0
 for shifts in positions:
  total+=1
  for k in moving:
   off=shifts[k] if isinstance(shifts,dict) else shifts
   cur=sol[k].translate(off)
   for p in fix:
    a=np.array(cur.bounding_box());b=np.array(sol[p].bounding_box())
    if (np.minimum(a[3:],b[3:])-np.maximum(a[:3],b[:3])<.00001).any():continue
    val=(cur^sol[p]).volume()
    if val>.0001:
     cnt+=1
     if cnt<5:print('interference',tag,p,k,off,val)
 print(tag,total,'poses',cnt,'intersections',flush=True)
 return cnt
fix=['Tray'];errs=0
def bent(axis):
 m=parts['Lid'].copy()
 x,y,z=m.vertices.copy().T
 if axis=='x':
  zone=(abs(x-27)>25)&(abs(y-19.55)<3.9)
  q=np.clip((23.2-z)/10.92,0,1)
  m.vertices[zone,0]-=(np.sign(x-27)*.78*q*q*(3-q)*.5)[zone]
 else:
  zone=(abs(x-38.8)<2.93)&(abs(y-19.55)>14.8)&(abs(y-19.55)<17.54)
  q=np.clip((23.2-z)/9,0,1)
  m.vertices[zone,1]+=(np.sign(y-19.55)*.76*q*q*(3-q)*.5)[zone]
 return volume(m)
sol['X']=bent('x');sol['Y']=bent('y')
print("old keeper overlap mm3", (sol['Body']^sol['Old']).volume())
module=['Body','Bezel','Touch','Socket']
def stroke(d,step=.2):return [(0,0,x) for x in np.linspace(d,0,round(abs(d)/step)+1)]
errs=check('1 insert module',['Lid'],module,stroke(-15))
errs+=check('2 insert pad',['Lid']+module,['Pad'],stroke(-10))
errs+=check('3 cover insert',['Y','Pad']+module,['Keeper'],stroke(-14))
errs+=check('4 pass plug',['Lid','Pad','Keeper']+module,['Plug'],stroke(-12))
errs+=check('4b pass already plugged',['Y','Pad','Plug']+module,['Keeper'],stroke(-14))
fix=['Tray']
for group in [['LiPo','pcm'],['Bridge'],board,['X','Keeper','Pad','Plug','fpc','feed']+module]:
 errs+=check(group[0],fix,group,stroke(20,.25))
 fix+=group
fix[fix.index("X")]="Lid"
# End-stop insertion. Tool measured from exterior of tray. 1.4 mm wide tip x 0.7 mm high.
for side in (-1,1):
 errs+=check('drop knob at stop '+str(side),['Tray','Bridge'],['knob'],[(side,0,z) for x,y,z in stroke(20,.25)])
# At either starting position insert tool against the long side of the knob.
# Sweep the knob, then extract. Tool overlaps the y-extent of the knob by 0.75 mm.
sol['probe']=volume(box(9.4-.7,-6.,12.2,1.40,8.1,.70))
for side in (-1,1):
 for dz in (-.2,0.,.2):
  pts=[]
  for depth in np.linspace(-2.1,0,22):pts.append((side,depth))
  for pos in np.linspace(side,-side,41):pts.append((pos,0))
  for depth in np.linspace(0,-2.1,22):pts.append((-side,depth))
  moves=[{'knob':(x,0,0),'probe':(x+side*1.51,y,dz)} for x,y in pts]
  errs+=check('probe stroke '+str((side,dz)),[k for k in fix if k!='knob'],['knob','probe'],moves)
  for m in moves:
   assert (sol['probe'].translate(m['probe'])^sol['knob'].translate(m['knob'])).volume()<.0001
errs+=check('USB plug',fix,['plugtest'],[(0,y,0) for y in np.linspace(10,0,41)])
for i,k in enumerate(fix):
 for j in fix[:i]:
  if k not in shell+module+['Plug','Pad'] and j not in shell+module+['Plug','Pad']:continue
  v=(sol[k]^sol[j]).volume()
  if v>.0001:
   print('FINAL collision',k,j,v);errs+=1
print("errors",errs)
assert errs==0
