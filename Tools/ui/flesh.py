"""flesh.py - sculpts UI pieces out of flesh: height + colour fields in numpy, lit for real in Cycles (wet, translucent)."""
import numpy as np, math, sys
from scipy.ndimage import gaussian_filter, zoom
from scipy.spatial import cKDTree
RNG=np.random.RandomState(7)
def fbm(h,w,scale,octv=5,gain=.5,seed=0):
    r=np.random.RandomState(seed); out=np.zeros((h,w)); a=1; t=0
    for o in range(octv):
        s=max(scale/2**o,2); gh,gw=int(h/s)+4,int(w/s)+4; g=r.normal(size=(gh,gw)); z=zoom(g,(h/(gh-3),w/(gw-3)),order=3)[:h,:w]; out+=a*z; t+=a*a; a*=gain
    return out/math.sqrt(t)
def ridges(h,w,scale,seed,p=8): return np.exp(-np.abs(fbm(h,w,scale,3,.45,seed))*p)
def catmull(P,n=400):
    P=np.array(P,float); P=np.vstack([2*P[0]-P[1],P,2*P[-1]-P[-2]]); out=[]
    for i in range(1,len(P)-2):
        t=np.linspace(0,1,n//(len(P)-3),endpoint=False)[:,None]; a,b,c,d=P[i-1:i+3]; out.append(.5*((2*b)+(c-a)*t+(2*a-5*b+4*c-d)*t**2+(3*b-a-3*c+d)*t**3))
    return np.vstack(out+[P[-2:-1]])
def tube(X,Y,pts):
    """distance across, signed offset, 0..1 along"""
    T=np.gradient(pts,axis=0); T/=np.linalg.norm(T,axis=1,keepdims=True)+1e-9; N=np.stack([-T[:,1],T[:,0]],1)
    d,i=cKDTree(pts).query(np.stack([X.ravel(),Y.ravel()],1),workers=2); off=((np.stack([X.ravel(),Y.ravel()],1)-pts[i])*N[i]).sum(1)
    return d.reshape(X.shape),off.reshape(X.shape),(i/len(pts)).reshape(X.shape)
def render(path,H,col,mask,W,Hh,res,samples=40,glow=None,rough=.28,key=1.0,wet=None):
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True); h,w=H.shape
    xs=np.linspace(-W/2,W/2,w); ys=np.linspace(Hh/2,-Hh/2,h); X,Y=np.meshgrid(xs,ys); co=np.stack([X,Y,H],-1).reshape(-1,3).astype(np.float32)
    idx=np.arange(h*w).reshape(h,w); q=np.stack([idx[1:,:-1],idx[1:,1:],idx[:-1,1:],idx[:-1,:-1]],-1).reshape(-1,4)
    if mask is not None: q=q[mask.reshape(-1)[q].all(1)]
    me=bpy.data.meshes.new('f'); me.vertices.add(len(co)); me.vertices.foreach_set('co',co.ravel()); me.loops.add(len(q)*4); me.loops.foreach_set('vertex_index',q.ravel().astype(np.int32)); me.polygons.add(len(q)); me.polygons.foreach_set('loop_start',np.arange(0,len(q)*4,4,dtype=np.int32)); me.update(calc_edges=True); me.polygons.foreach_set('use_smooth',np.ones(len(q),bool))
    def attr(n,a):
        v=me.color_attributes.new(n,'FLOAT_COLOR','POINT'); c=np.ones((h*w,4),np.float32); c[:,:3]=a.reshape(-1,3); v.data.foreach_set('color',c.ravel())
    attr('c',np.clip(col,0,1)); attr('g',np.zeros_like(col) if glow is None else glow); attr('r',np.repeat((rough if np.ndim(rough) else np.full(H.shape,rough))[...,None],3,-1))
    attr('w',np.repeat((np.full(H.shape,.55) if wet is None else wet)[...,None],3,-1))
    o=bpy.data.objects.new('f',me); bpy.context.collection.objects.link(o)
    m=bpy.data.materials.new('m'); m.use_nodes=True; n=m.node_tree; b=n.nodes['Principled BSDF']; me.materials.append(m)
    for nm,tgt in (('c','Base Color'),('g','Emission Color'),('r','Roughness'),('w','Coat Weight')):
        a=n.nodes.new('ShaderNodeVertexColor'); a.layer_name=nm; n.links.new(a.outputs['Color'],b.inputs[tgt])
    b.inputs['Emission Strength'].default_value=1; b.inputs['Subsurface Weight'].default_value=.35; b.inputs['Subsurface Radius'].default_value=(.22,.05,.03); b.inputs['Subsurface Scale'].default_value=.6
    b.inputs['Coat Roughness'].default_value=.08; b.inputs['Specular IOR Level'].default_value=.45
    def area(loc,size,e,c):
        l=bpy.data.lights.new('a','AREA'); l.energy=e*key; l.size=size; l.color=c; ob=bpy.data.objects.new('a',l); ob.location=loc
        from mathutils import Vector
        ob.rotation_mode='QUATERNION'; ob.rotation_quaternion=(-Vector(loc)).to_track_quat('-Z','Y'); bpy.context.collection.objects.link(ob)
    area((-W*.45,Hh*.75,W*.35),W*.18,W*W*7,(1,.93,.84)); area((W*.55,-Hh*.5,W*.22),W*.25,W*W*.7,(1,.35,.25)); area((W*.2,Hh*.9,W*.12),W*.1,W*W*1.3,(.55,.75,1))
    cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=W; c=bpy.data.objects.new('c',cam); c.location=(0,0,20); bpy.context.collection.objects.link(c); s=bpy.context.scene; s.camera=c
    s.render.engine='CYCLES'; s.cycles.samples=samples; s.cycles.use_denoising=True; s.render.resolution_x,s.render.resolution_y=res; s.render.film_transparent=True; s.view_settings.view_transform='AgX'; s.view_settings.look='AgX - Medium High Contrast'; s.render.filepath=path; bpy.ops.render.render(write_still=True)
