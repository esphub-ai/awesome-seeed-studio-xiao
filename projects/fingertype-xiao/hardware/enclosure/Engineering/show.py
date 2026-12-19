from visual import *
import vtk
from vtk.util.numpy_support import numpy_to_vtk,numpy_to_vtkIdTypeArray
def rgb(c):return tuple(int(c[i:i+2],16)/255 for i in (0,2,4))
r=vtk.vtkRenderer();r.SetBackground(*rgb('eaf0f2'))
rw=vtk.vtkRenderWindow();rw.SetOffScreenRendering(1);rw.AddRenderer(r);rw.SetSize(1680,884);rw.SetMultiSamples(4)
scene=t.Scene()
for k,(m,c,stage) in objs.items():
 if k=='knob':m=m.copy().apply_translation([-1,0,0]);c='ffffff'
 col=rgb(c)
 m.visual.vertex_colors=np.array([*col,1])*255
 scene.add_geometry(m,node_name=k,geom_name=k)
 p=vtk.vtkPoints();p.SetData(numpy_to_vtk(m.vertices.astype('d'),deep=True))
 a=vtk.vtkCellArray();a.SetCells(len(m.faces),numpy_to_vtkIdTypeArray(np.c_[np.full(len(m.faces),3),m.faces].ravel().astype('int64'),deep=True))
 g=vtk.vtkPolyData();g.SetPoints(p);g.SetPolys(a)
 n=vtk.vtkPolyDataNormals();n.SetInputData(g);n.SetFeatureAngle(35);n.Update()
 mapper=vtk.vtkPolyDataMapper();mapper.SetInputData(n.GetOutput())
 ac=vtk.vtkActor();ac.SetMapper(mapper);pr=ac.GetProperty();pr.SetColor(*col);pr.SetAmbient(.23);pr.SetDiffuse(.79);pr.SetSpecular(.13);pr.SetSpecularPower(26);pr.SetInterpolationToPhong()
 r.AddActor(ac)
scene.export('Y6-R6.3.glb')
cam=r.GetActiveCamera();cam.ParallelProjectionOn()
for key,target,vec,scale in [('body',(27,19.55,12.5),(34,-100,57),30),('detail',(9.4,0,13.7),(7,-100,6),6.15)]:
 cam.SetFocalPoint(*target);cam.SetPosition(*np.add(target,vec));cam.SetViewUp(0,0,1);cam.SetParallelScale(scale);r.ResetCameraClippingRange()
 rw.Render();w=vtk.vtkWindowToImageFilter();w.SetInput(rw);w.Update()
 wr=vtk.vtkPNGWriter();wr.SetInputData(w.GetOutput());wr.SetFileName(key+'.png');wr.Write()
