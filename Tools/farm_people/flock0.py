import bpy,math
from mathutils import Matrix,Vector as V
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='in/Flock.glb'); o=[o for o in bpy.data.objects if o.type=='MESH'][0]
o.data.transform(Matrix.Rotation(math.radians(-56.8),4,'Z')@Matrix.Translation(V((.06,-.07,0)))@o.matrix_world); o.parent=None; o.matrix_world=Matrix()
for e in list(bpy.data.objects):
    if e is not o: bpy.data.objects.remove(e)
bpy.ops.export_scene.gltf(filepath='in/FlockF.glb',export_format='GLB')
import numpy as np
from scipy.cluster.vq import kmeans2
X=np.array([v.co[:] for v in o.data.vertices])
for z in (.02,.1,.2,.3,.36):
    s=X[abs(X[:,2]-z)<.012]; c,l=kmeans2(s[:,:2],4,seed=3,minit='++'); print('Z',z,sorted(c.round(3).tolist(),key=lambda q:(q[1]>0,q[0])))
