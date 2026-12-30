"""drape.py <Sit|Hunch|Kneel|Floor|Pew> [render]  a person in a pew with a blanket over his head: posed, draped (Blender's cloth), tied at the neck, and on bones that rest that way"""
import bpy,bmesh,sys,math,time,os
from mathutils import Vector,Matrix
from mathutils.bvhtree import BVHTree
import numpy as np
V=Vector; kind=sys.argv[1]; t0=time.time(); rnd=np.random.default_rng(dict(Sit=1,Hunch=2,Kneel=3,Floor=4,Pew=5)[kind])
POSE=dict(
 Sit=dict(spine_01=(-4,0,0),spine_02=(6,0,0),spine_03=(6,0,0),spine_04=(6,0,0),neck_01=(10,0,0),head=(14,0,4),thigh_l=(-80,0,6),thigh_r=(-80,0,-6),calf_l=(80,0,-4),calf_r=(80,0,4),upperarm_l=(-24,20,0),upperarm_r=(-24,-20,0),lowerarm_l=(-42,22,-20),lowerarm_r=(-42,-22,20)),
 Hunch=dict(spine_01=(12,0,0),spine_02=(12,0,0),spine_03=(10,0,2),spine_04=(9,0,0),neck_01=(10,0,0),head=(8,0,-7),thigh_l=(-82,0,9),thigh_r=(-82,0,-9),calf_l=(88,0,-6),calf_r=(82,0,6),upperarm_l=(-62,16,0),upperarm_r=(-62,-16,0),lowerarm_l=(-75,10,-22),lowerarm_r=(-75,-10,22)),
 Kneel=dict(spine_01=(6,0,0),spine_02=(6,0,0),spine_03=(8,0,0),spine_04=(8,0,0),neck_01=(12,0,0),head=(18,0,0),thigh_l=(-14,0,3),thigh_r=(-14,0,-3),calf_l=(98,0,0),calf_r=(98,0,0),foot_l=(50,0,0),foot_r=(50,0,0),upperarm_l=(-40,18,0),upperarm_r=(-40,-18,0),lowerarm_l=(-82,14,-26),lowerarm_r=(-82,-14,26)))
bpy.ops.wm.open_mainfile(filepath='/home/claude/qfoes/out/Extra.blend'); A=next(o for o in bpy.data.objects if o.type=='ARMATURE'); ob=next(o for o in bpy.data.objects if o.type=='MESH'); sc=bpy.context.scene; W=A.matrix_world.copy(); pers=kind in POSE
def box(c,s,rx=0,name='pew'):
    bm=bmesh.new(); bmesh.ops.create_cube(bm,size=1); M=Matrix.Translation(V(c))@Matrix.Rotation(rx,4,'X')@Matrix.Diagonal((*s,1)); bm.transform(M); m=bpy.data.meshes.new(name); bm.to_mesh(m); bm.free(); o=bpy.data.objects.new(name,m); sc.collection.objects.link(o); return o
solid=[box((0,0,-.05),(8,8,.1),0,'floor')]
if kind in('Sit','Hunch','Pew'): solid+=[box((0,-.02,.44),(3.4,.40,.035)),box((0,.21,.68),(3.4,.03,.52),-.10),box((0,.25,.96),(3.4,.07,.04))]     # quarters_props.pew(), turned to face the way he does
if pers:
    for b in A.pose.bones: b.matrix_basis=Matrix()
    bpy.context.view_layer.update()
    for b in A.pose.bones:
        if b.name in POSE[kind]:
            x,y,z=[math.radians(v) for v in POSE[kind][b.name]]; Rw=(Matrix.Rotation(z,3,'Z')@Matrix.Rotation(y,3,'Y')@Matrix.Rotation(x,3,'X')).to_4x4(); m=b.matrix.copy(); t=Matrix.Translation(m.to_translation()); b.matrix=t@Rw@t.inverted()@m; bpy.context.view_layer.update()
    p=A.pose.bones['pelvis']; m=p.matrix.copy(); w=W@m.to_translation(); aim=V((0,.05,.60)) if kind!='Kneel' else V((0,.05,.53)); m=Matrix.Translation(W.inverted()@aim-m.to_translation())@m; p.matrix=m; bpy.context.view_layer.update()
    dg=bpy.context.evaluated_depsgraph_get(); ev=ob.evaluated_get(dg); me=bpy.data.meshes.new_from_object(ev); me.transform(ob.matrix_world); low=min(v.co.z for v in me.vertices); print(kind,'lowest',round(low,3),flush=True)
    HB={b.name:W@b.head for b in A.pose.bones}; tip=W@A.pose.bones['head'].tail
    body=bpy.data.objects.new('coll',me); sc.collection.objects.link(body); bpy.context.view_layer.objects.active=body; body.select_set(True); d=body.modifiers.new('d','DECIMATE'); d.ratio=.16; bpy.ops.object.modifier_apply(modifier='d'); solid.append(body)
# ---- how far everything is from him, the pew and the floor
from scipy.ndimage import map_coordinates
from scipy.spatial import cKDTree
def dbox(p,c,h,rx=0):
    q=p-np.array(c); ca,sa=math.cos(-rx),math.sin(-rx); y=q[:,1]*ca-q[:,2]*sa; z=q[:,1]*sa+q[:,2]*ca; q=np.stack([q[:,0],y,z],1); d=np.abs(q)-np.array(h)/2; o=np.linalg.norm(np.maximum(d,0),axis=1)+np.minimum(d.max(1),0); return o
BOX=[((0,-.02,.44),(3.4,.40,.035),0),((0,.21,.68),(3.4,.03,.52),-.10),((0,.25,.96),(3.4,.07,.04),0)] if kind in('Sit','Hunch','Pew') else []
if pers:
    H=.0125; co=np.array([v.co[:] for v in body.data.vertices]); lo=co.min(0)-.08; hi=co.max(0)+.08; N=np.ceil((hi-lo)/H).astype(int)+1; bm=bmesh.new(); bm.from_mesh(body.data); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); T=BVHTree.FromBMesh(bm); bm.free(); F=np.empty(N,np.float32)
    for i in range(N[0]):
        for j in range(N[1]):
            for k in range(N[2]):
                p=V((lo[0]+i*H,lo[1]+j*H,lo[2]+k*H)); c,n,_,d=T.find_nearest(p); F[i,j,k]=d if (p-c).dot(n)>=0 else -d
    from scipy.ndimage import gaussian_filter
    F=gaussian_filter(F,.7); print('field',F.shape,round(time.time()-t0),flush=True)
def dist(p):
    d=p[:,2].copy()
    for c,h,rx in BOX: d=np.minimum(d,dbox(p,c,h,rx))
    if pers: g=((p-lo)/H).T; q=map_coordinates(F,g,order=1,mode='nearest'); out=np.linalg.norm(np.maximum(np.maximum(lo-p,p-hi),0),axis=1); d=np.minimum(d,q+out)
    return d
def grad(p):
    e=.006; g=np.stack([dist(p+np.eye(3)[k]*e)-dist(p-np.eye(3)[k]*e) for k in range(3)],1); return g/np.maximum(np.linalg.norm(g,axis=1,keepdims=True),1e-6)
# ---- the blanket: position based, a colour at a time
nx,ny=130,148; wx,wy=2.0,2.28; ii,jj=np.meshgrid(np.arange(nx+1),np.arange(ny+1),indexing='xy'); u=ii.ravel()/nx; v=jj.ravel()/ny; idx=lambda i,j:j*(nx+1)+i
X=np.zeros((len(u),3)); x=(u-.5)*wx; y=(v-.5)*wy; sx,sy=wx/nx,wy/ny
if pers: crown=co[co[:,2].argmax()]; cy=crown[1]-dict(Sit=.12,Hunch=.10,Kneel=.02)[kind]; X[:]=np.stack([x,cy+y,np.full(len(u),co[:,2].max()+.02)+.012*np.sin(x*9+1)*np.cos(y*7)],1)
else: f=.45; X[:]=np.stack([x*f+.05*np.sin(y*17),y*f*.85-(.05 if kind=='Pew' else 0),(.85 if kind=='Pew' else .55)+.12*np.sin(x*21+y*5)+.09*np.sin(y*26-x*8)+rnd.normal(size=len(u))*.003],1)
C=[]
def con(di,dj,L,k):
    I=ii.ravel(); J=jj.ravel(); ok=(I+di<=nx)&(J+dj<=ny)&(J+dj>=0)&(I+di>=0); a=idx(I,J)[ok]; b=idx(I+di,J+dj)[ok]; key=(I[ok]//max(abs(di),1))%2 if di else (J[ok]//max(abs(dj),1))%2
    for c in (0,1): C.append((a[key==c],b[key==c],L,k))
con(1,0,sx,1.); con(0,1,sy,1.); con(1,1,math.hypot(sx,sy),.35); con(1,-1,math.hypot(sx,sy),.35); con(2,0,2*sx,.10); con(0,2,2*sy,.10); con(4,0,4*sx,.02); con(0,4,4*sy,.02)
PIN=np.nonzero(np.hypot(X[:,0]-crown[0],X[:,1]-crown[1])<.045)[0] if pers else np.zeros(0,int); S0=X.copy(); vel=np.zeros_like(X); THICK=.009; dt=1/60/6; pairs=None
def step(n,cord=0.,drag=1.5):
    global X,vel,pairs
    for t in range(n):
        for sub in range(6):
            vel[:,2]-=9.8*dt; vel*=math.exp(-drag*dt); P0=X.copy(); X=X+vel*dt
            for it in range(5):
                for a,b,L,k in C:
                    d=X[b]-X[a]; l=np.linalg.norm(d,axis=1); 
                    m=(l-L)/np.maximum(l,1e-9)*.5*k; 
                    q=d*m[:,None]; X[a]+=q; X[b]-=q
                if it in (1,4):
                    if pairs is not None and len(pairs):
                        a,b=pairs.T; d=X[b]-X[a]; l=np.linalg.norm(d,axis=1); m=np.where(l<.0125,(l-.0125)/np.maximum(l,1e-9)*.35,0); q=d*m[:,None]; np.add.at(X,a,q); np.add.at(X,b,-q)
                    if cord:
                        rel=X-neck; h=rel@axis; near=np.nonzero((np.abs(h)<.022)&(np.linalg.norm(rel-h[:,None]*axis,axis=1)<.42))[0]; r=rel[near]-h[near,None]*axis; R=np.linalg.norm(r,axis=1); want=np.maximum(cord,.0); m=np.maximum(R-want,0); X[near]-=r/np.maximum(R,1e-6)[:,None]*(m*.25)[:,None]
                    if len(PIN) and it==4: X[PIN,:2]+=(S0[PIN,:2]-X[PIN,:2])*.5
                    D=dist(X); s_=np.nonzero(D<THICK)[0]
                    if len(s_): G=grad(X[s_]); X[s_]+=G*(THICK-D[s_])[:,None]
            vel=(X-P0)/dt
            D=dist(X); s_=D<THICK+.003; 
            if s_.any(): G=grad(X[s_]); vn=(vel[s_]*G).sum(1,keepdims=True); vel[s_]=np.maximum(vn,0)*G+(vel[s_]-vn*G)*(.55 if not pers else .35)
            sp=np.linalg.norm(vel,axis=1,keepdims=True); vel*=np.minimum(1,2.5/np.maximum(sp,1e-6))
        if t%3==0:
            q=cKDTree(X).query_pairs(.016,output_type='ndarray'); g=(np.abs(ii.ravel()[q[:,0]]-ii.ravel()[q[:,1]])>1)|(np.abs(jj.ravel()[q[:,0]]-jj.ravel()[q[:,1]])>1); pairs=q[g]
    print(kind,'t',round(time.time()-t0),'speed',round(float(np.linalg.norm(vel,axis=1).mean()),3),'inside',int((dist(X)<0).sum()),'pairs',len(pairs),flush=True)
step(130 if pers else 110)
if pers:
    neck=np.array(HB['neck_01'].lerp(HB['head'],.35)[:]); axis=np.array((HB['head']-HB['neck_01']).normalized()[:])
    if False:
        for r in np.linspace(.34,.118,40): step(2,r)
        step(30,.118,5.)
    step(30,0.,14.)
else: step(40,0,4.)
m=bpy.data.meshes.new('blanket'); fs=[(idx(i,j),idx(i+1,j),idx(i+1,j+1),idx(i,j+1)) for j in range(ny) for i in range(nx)]; m.from_pydata(X.tolist(),[],fs); L=m.uv_layers.new(name='UVMap'); li=np.empty(len(m.loops),int); m.loops.foreach_get('vertex_index',li); L.data.foreach_set('uv',np.stack([u*wx,v*wy],1)[li].ravel())
[setattr(p,'use_smooth',True) for p in m.polygons]; cl=bpy.data.objects.new('blanket',m); sc.collection.objects.link(cl)
bpy.ops.wm.save_as_mainfile(filepath='/home/claude/extra/out/%s_sim.blend'%kind); print('done',kind,round(time.time()-t0))
