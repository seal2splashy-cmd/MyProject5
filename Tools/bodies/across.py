"""across.py - metres of body to one whole picture, for everybody (bodies_ue59.py's WHO).   python across.py <folder>   Blender's Python"""
import bpy, sys, glob, os, json, math
import numpy as np
o={}
for f in sorted(sum([glob.glob(sys.argv[1]+'/%s/SKM_*.fbx'%d) for d in ('people','farm','archive','lockdown','smile')],[])):
    try:
        bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=f)
        A=U=0.; H=0; T=0
        for ob in bpy.data.objects:
            if ob.type!='MESH': continue
            m=ob.data; m.calc_loop_triangles(); n=len(m.loop_triangles); v=np.empty(len(m.vertices)*3); m.vertices.foreach_get('co',v); v=v.reshape(-1,3)
            W=np.array(ob.matrix_world); v=v@W[:3,:3].T+W[:3,3]; t=np.empty(n*3,int); m.loop_triangles.foreach_get('vertices',t); t=t.reshape(-1,3); l=np.empty(n*3,int); m.loop_triangles.foreach_get('loops',l); l=l.reshape(-1,3)
            uv=np.empty(len(m.loops)*2); m.uv_layers.active.data.foreach_get('uv',uv); uv=uv.reshape(-1,2)
            a=v[t]; A+=.5*np.linalg.norm(np.cross(a[:,1]-a[:,0],a[:,2]-a[:,0]),axis=1).sum(); q=uv[l]; e1=q[:,1]-q[:,0]; e2=q[:,2]-q[:,0]; U+=.5*np.abs(e1[:,0]*e2[:,1]-e1[:,1]*e2[:,0]).sum(); H=max(H,v[:,2].max()-v[:,2].min()); T+=n
        o[os.path.basename(f)[:-4]]=dict(across=round(math.sqrt(A/U),3),area=round(A,2),uv=round(U,3),high=round(H,2),tris=T); print(os.path.basename(f),o[os.path.basename(f)[:-4]],flush=True)
    except Exception as x: print(f,x,flush=True)
