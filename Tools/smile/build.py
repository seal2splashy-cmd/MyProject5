"""stage 2: head, eyes, hair, shears, all of it in one mesh with one skeleton. /tmp/v1.blend -> /tmp/v2.blend (cm)"""
import bpy,bmesh,math,collections,random,sys,numpy as np; from mathutils import Vector,Matrix,noise; from mathutils.bvhtree import BVHTree; from mathutils.kdtree import KDTree
bpy.ops.wm.open_mainfile(filepath='/tmp/v1.blend'); S=bpy.context.scene; pi=math.pi; rnd=random.Random(8)
clamp=lambda x,a=0.,b=1.:min(max(x,a),b); smooth=lambda a,b,x:(lambda t:t*t*(3-2*t))(clamp((x-a)/(b-a))); nz=lambda p,s=0.:noise.noise(Vector(p)+Vector((0,0,s)))
SLOTS=['suit','skin_head','lip','lid','mouth','teeth','tongue','eye','mask','mask_edge','brow','hair','hair_under','steel']; IX={n:i for i,n in enumerate(SLOTS)}
V,C_,WT,F_,NRM=[],[],[],[],{}
def vert(p,c=(0,0,0,1),wt=None): V.append(Vector(p)); C_.append(c); WT.append(wt or {}); return len(V)-1
def face(vs,slot,uv=None): F_.append((tuple(vs),IX[slot],uv or [(0,0)]*len(vs)))
def tube(P,R,WS,c,slot,n=8,cap=True,flat=1.):
    N=None; rings=[]
    for i,p in enumerate(P):
        d=(P[min(i+1,len(P)-1)]-P[max(i-1,0)]).normalized(); N=(d.orthogonal() if N is None else N-d*N.dot(d)).normalized(); Q=d.cross(N); r=R[i] if isinstance(R,(list,tuple)) else R
        rings.append([vert(p+(N*math.cos(2*pi*k/n)+Q*math.sin(2*pi*k/n)*flat)*r,c,WS[i] if isinstance(WS,list) else WS) for k in range(n)])
    for a,b in zip(rings,rings[1:]):
        for k in range(n): face((a[k],a[(k+1)%n],b[(k+1)%n],b[k]),slot)
    if cap:
        for r_,fl in((rings[0],True),(rings[-1],False)):
            m=vert(sum((V[i] for i in r_),Vector())/n,c,WT[r_[0]])
            for k in range(n): face((r_[(k+1)%n],r_[k],m) if fl else (r_[k],r_[(k+1)%n],m),slot)
AR=S.objects['RIG']; BONES={b.name:b.head_local.copy() for b in AR.data.bones}; PAR={b.name:b.parent.name if b.parent else None for b in AR.data.bones}
# ---------------------------------------------------------------- body
B=S.objects['B_Tailored Suit - A Pose']; g={q.index:q.name for q in B.vertex_groups}; ul=B.data.uv_layers.active.data
for v in B.data.vertices: vert(v.co,(0,0,0,1),{g[q.group]:q.weight for q in v.groups})
for p in B.data.polygons: face(p.vertices[:],'suit',[tuple(ul[i].uv) for i in p.loop_indices])
SUIT=BVHTree.FromPolygons(V,[f for f,_,_ in F_]); print('body',len(V))
# ---------------------------------------------------------------- the head looked a little to one side: straight, for the game to turn
ob=lambda n:S.objects['H_'+n]; cen=lambda me:sum((v.co for v in me.vertices),Vector())/len(me.vertices); eL,eR=cen(ob('Eyeball L').data),cen(ob('Eyeball R').data); ax=(eL-eR).normalized(); mid=(eL+eR)/2
PV=Vector((mid.x+.004,-.030,1.545)); Q=ax.rotation_difference(Vector((1,0,0))); X=Matrix.Translation(PV)@Q.to_matrix().to_4x4()@Matrix.Translation(-PV); X=Matrix.Translation((-(X@mid).x,0,0))@X; print('turned',math.degrees(Q.angle),'eyes now',X@eL,X@eR)
def st(p): w=smooth(1.470,1.530,p.z); return p.lerp(X@p,w)
img=next(n.image for n in ob('Head').data.materials[0].node_tree.nodes if n.type=='TEX_IMAGE' and n.image.colorspace_settings.name=='sRGB'); w_,h_=img.size; px=np.empty(w_*h_*4,np.float32); img.pixels.foreach_get(px); px=px.reshape(h_,w_,4)[...,:3].mean(2)
bm=bmesh.new(); bm.from_mesh(ob('Head').data); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=1e-6); uv=bm.loops.layers.uv.active; bm.verts.ensure_lookup_table(); bm.verts.index_update(); lum=[]
for v in bm.verts: a=[float(px[int((l[uv].uv.y%1)*h_)%h_,int((l[uv].uv.x%1)*w_)%w_]) for l in v.link_loops if l.face.material_index==0]; lum.append(sum(a)/len(a) if a else -1)
L_={v:lum[v.index] for v in bm.verts}
# the two long locks: from their tips up to where they join the rest. Their middles are kept for the new hair
lock=set(); q=[v for v in bm.verts if v.co.z<1.41]; lock.update(q)
while q:
    v=q.pop()
    for e in v.link_edges:
        o=e.other_vert(v)
        if o not in lock and o.co.z<1.602 and (o.co.z<1.50 or lum[o.index]<.32) and abs(o.co.x+.012)>.048 and not any(math.hypot(o.co.x-c.x,o.co.z-c.z)<.0265 and o.co.y<-.055 for c in(eL,eR)): lock.add(o); q.append(o)
LC={}
for s,sg in(('l',1),('r',-1)):
    bins=collections.defaultdict(list); [bins[round(v.co.z/.012)].append(st(v.co)) for v in lock if (v.co.x+.012)*sg>0]; LC[s]=sorted([sum(b,Vector())/len(b) for k,b in bins.items() if len(b)>3],key=lambda p:-p.z); print('lock',s,len(LC[s]),[round(c,3) for c in LC[s][0]],[round(c,3) for c in LC[s][-1]])
RIM=[e.other_vert(v) for v in lock for e in v.link_edges if e.other_vert(v) not in lock]; LK_=[L_[v] for v in bm.verts if v not in lock]; bmesh.ops.delete(bm,geom=list(lock),context='VERTS'); L_={v:l for v,l in L_.items() if v not in lock} if False else {v:LK_[k] for k,v in enumerate(bm.verts)}
# her temples. Hair had grown through them: cut that out as far as clean skin, and grow the skin back over
ell=lambda p,c,a,q:((p.x-c.x)/a)**2+((p.z-c.z)/q)**2<1
def bad(v):
    p=v.co; return 1.500<p.z<1.600 and abs(p.x+.012)>.040 and p.y<-.044 and L_.get(v,1)<.42 and not ell(p,eL,.0262,.0135) and not ell(p,eR,.0262,.0135) and not(p.z<1.552 and p.y<-.070)
kill={v for v in bm.verts if bad(v)}; kill|={v for v in bm.verts if v not in kill and sum(e.other_vert(v) in kill for e in v.link_edges)>=.6*len(v.link_edges)}; print('hair in her skin',len(kill)); bmesh.ops.delete(bm,geom=list(kill),context='VERTS')
seen=set(); isl=[]
for v in bm.verts:                                                         # crumbs
    if v in seen: continue
    st_=[v]; seen.add(v); I=[]
    while st_:
        q=st_.pop(); I.append(q)
        for e in q.link_edges:
            o=e.other_vert(q)
            if o not in seen: seen.add(o); st_.append(o)
    isl.append(I)
isl.sort(key=len); print('pieces',[len(I) for I in isl][-6:]); bmesh.ops.delete(bm,geom=[v for I in isl[:-1] if len(I)<400 for v in I],context='VERTS')
import ctypes; so=ctypes.CDLL('/home/claude/bunny/bake.so'); PT=lambda a:a.ctypes.data_as(ctypes.c_void_p); T_=np.array([[c for l in f.loops for c in l[uv].uv]+[1.]*9 for f in bm.faces if len(f.verts)==3 and f.material_index in(0,4)],np.float32); cov=np.zeros((4096,4096,4),np.float32); so.raster(PT(T_),len(T_),PT(cov)); free=cov[...,3]==0; ii=np.pad(np.cumsum(np.cumsum(free,0,dtype=np.int64),1),((1,0),(1,0))); SQ=620; spots=[]
for y in range(0,4096-SQ,40):
    for x in range(0,4096-SQ,40):
        if ii[y+SQ,x+SQ]-ii[y,x+SQ]-ii[y+SQ,x]+ii[y,x]==SQ*SQ and all(abs(x-a)>=SQ or abs(y-c)>=SQ for a,c in spots): spots.append((x,y))
print('free places on the picture',spots[:6]); del cov,free,ii
import json; PJ=[spots[0],spots[1],SQ]; bmesh.ops.triangulate(bm,faces=[f for f in bm.faces if len(f.verts)>3])
# ear stumps and the band they stood on: gone, the scalp closed over them like a skin
low=[]
for n in('Bunny Ear L','Bunny Ear R'): P=sorted(ob(n).data.vertices,key=lambda v:v.co.z)[:40]; low.append(sum((v.co for v in P),Vector())/len(P))
print('ears stood at',low); pony=ob('Ponytail').data; REG=set()
bm.normal_update()
for v in bm.verts:
    if v.co.z>1.655 and (any((v.co-c).length<.034 for c in low) or (abs(v.co.y-(low[0].y+low[1].y)/2)<.026 and v.co.z>1.66)): REG.add(v)
pt=max(pony.vertices,key=lambda v:v.co.z).co; REG|={v for v in bm.verts if v.co.z>1.672 and (Vector((v.co.x-(pt.x+.012),v.co.y-(pt.y-.004),0))).length<.044}
print('pony root',pt,len(REG))
for it in range(700):
    N={v:sum((e.other_vert(v).co for e in v.link_edges),Vector())/len(v.link_edges) for v in REG}
    for v,p in N.items(): v.co=p
cx=Vector((-.012,-.02,1.60)); REG={v for v in REG if v.is_valid}
for v in REG:                                                              # a membrane is too flat for a skull
    d=min((v.co-o.co).length for o in v.link_edges[0].verts if o is not v) if v.link_edges else 0; v.co+=(v.co-cx).normalized()*.0035
# ---------------------------------------------------------------- jaw: what's under the cut goes with it, and it fades out into the cheek
HOLE=[e for e in bm.edges if e.is_boundary and 1.47<e.verts[0].co.z<1.56 and e.verts[0].co.y<-.05]; hs={v for e in HOLE for v in e.verts}; q=[min(hs,key=lambda v:v.co.y)]; hv=set(q)
while q:                                                                   # only the one round her teeth
    v=q.pop()
    for e in v.link_edges:
        o=e.other_vert(v)
        if e.is_boundary and o in hs and o not in hv: hv.add(o); q.append(o)
hp=[st(v.co) for v in hv]; x0,x1=min(p.x for p in hp),max(p.x for p in hp); NB=24; UPZ,LOZ=[-9]*(NB+1),[9]*(NB+1)
for p in hp: k=round((p.x-x0)/(x1-x0)*NB); UPZ[k]=max(UPZ[k],p.z); LOZ[k]=min(LOZ[k],p.z)
MOUTHP=[tuple(p) for p in hp]; print('mouth',len(hp),round(x0,3),round(x1,3),'up',[round(z,3) for z in UPZ[::4]],'lo',[round(z,3) for z in LOZ[::4]])
known=[(k,(UPZ[k]+LOZ[k])/2) for k in range(NB+1) if UPZ[k]>0]
def zc(x):
    t=clamp((x-x0)/(x1-x0))*NB
    for (a,za),(b,zb) in zip(known,known[1:]):
        if a<=t<=b: return za+(zb-za)*(t-a)/(b-a)
    return known[0][1] if t<known[0][0] else known[-1][1]
HINGE=Vector((0,-.034,1.556)); BONES['jaw']=HINGE; PAR['jaw']='head'
def jawk(p):
    out=max(x0-p.x,p.x-x1,0); wd=.0022+.9*out+.012*smooth(-.095,-.05,p.y); up=zc(p.x)+out*.55; j=1-smooth(up-wd,up+wd,p.z); j*=smooth(-.036,-.074,p.y+.25*max(1.50-p.z,0)*0); return j*smooth(1.440,1.476,p.z+.35*max(-.055-p.y,0))
def headw(p,j=None):
    j=jawk(p) if j is None else j; n=smooth(1.545,1.470,p.z)*(1-j); d={'head':(1-j)*(1-n),'jaw':j}
    if n>0: a=smooth(1.500,1.445,p.z); d['neck_02']=n*(1-a); d['neck_01']=n*a
    return {k:w for k,w in d.items() if w>.003}
hid={}; HF=[]; DK={}
# her hairline: close the glints that were painted along it
D={v for v in bm.verts if v in REG or 0<=L_.get(v,1)<.20}; D0=set(D)
for _ in range(3): D|={e.other_vert(v) for v in D for e in v.link_edges}
for _ in range(3): D-={v for v in bm.verts if v in D and any(e.other_vert(v) not in D for e in v.link_edges)}
D={v for v in D|D0 if v.co.z>1.598 or v in D0}
for v in D: L_[v]=.0 if v.co.z>1.598 else L_[v]
for f in bm.faces:
    m=f.material_index; slot={0:'skin_head',1:'lip',2:'hair_under',3:'lid',4:'skin_head'}[m]
    if m in(0,4) and (all(v in REG or 0<=L_.get(v,1)<.20 for v in f.verts) and f.calc_center_median().z>1.525 and (f.calc_center_median().y>-.02 or f.calc_center_median().z>1.598)): slot='hair_under'
    for v in f.verts:
        if v not in hid:
            p=st(v.co); hid[v]=vert(p,(0,0,0,1),headw(p)); dark=1. if v in REG or 0<=L_.get(v,1)<.20 else 0.; DK[hid[v]]=dark
    F=[hid[v] for v in f.verts]; face(F,slot,[tuple(l[uv].uv) for l in f.loops]); HF.append(F)
bm.free(); HT=BVHTree.FromPolygons(V,HF); print('head',len(hid))
MP=[Vector(p) for p in MOUTHP]; EC={}
for s,sg in(('l',1),('r',-1)): q=max((V[i] for f,k,_ in F_ if k==IX['lid'] for i in f if V[i].x*sg>0 and abs(V[i].z-1.576)<.02),key=lambda p:p.x*sg); EC[sg]=q; print('eye corner',s,[round(c,3) for c in q],'mouth corner',[round(c,3) for c in max(MP,key=lambda p:p.x*sg)])
ec=collections.Counter(tuple(sorted(e)) for f,k,_ in F_ if k in(IX['skin_head'],IX['hair_under'],IX['lid'],IX['lip']) for e in zip(f,f[1:]+f[:1])); TORN={1:[],-1:[]}
for e,n in ec.items():
    if n==1:
        for i in e:
            p=V[i]; sg=1 if p.x>0 else -1
            if abs(p.x)>.044 and -.0835<p.y<-.066 and 1.538<p.z<1.5615 and min((q-p).length for q in MP)>.0072: TORN[sg].append((p.y,p.z))
print('torn',len(TORN[1]),len(TORN[-1]),TORN[-1][:6])
def zone(y,z,sg):
    if sg<0 and ((y+.0933)/.0050)**2+((z-1.5492)/.0100)**2<1: return True                # where one hair had gone right through her cheek
    if TORN[sg] and -.0850<y and 1.534<z<1.5630 and min((a-y)**2+(c-z)**2 for a,c in TORN[sg])<.0042**2 and min((q.y-y)**2+(q.z-z)**2 for q in MP if q.x*sg>.030)>.0045**2 and not(abs(z-EC[sg].z)<.0105 and y<EC[sg].y+.003): return True
    e=EC[sg]; fr=e.y-.001+smooth(.0165,.0105,abs(z-e.z+.001))*.0065 if z>e.z-.004 else e.y+.004-smooth(e.z-.013,e.z-.019,z)*.0065+smooth(1.543,1.534,z)*.0095
    return fr<y<-.0385 and 1.512<z<1.606 and min((q.y-y)**2+(q.z-z)**2 for q in MP if q.x*sg>.030)>.0068**2
def inzone(f): c=(V[f[0]]+V[f[1]]+V[f[2]])/3; return abs(c.x)>.036 and c.y<-.036 and zone(c.y,c.z,1 if c.x>0 else -1)
F_=[q for q in F_ if not(q[1] in(IX['skin_head'],IX['hair_under'],IX['lid']) and inzone(q[0]))]; HF=[f for f in HF if not inzone(f)]; HT=BVHTree.FromPolygons(V,HF)
for sd,sg in((0,1),(1,-1)):                                                # the skin that grew back: the smoothest sheet that meets what's round it
    Y=[-.108+.001*k for k in range(82)]; Z=[1.492+.001*k for k in range(122)]; G=np.full((len(Z),len(Y)),np.nan)
    for a,z in enumerate(Z):
        for c,y in enumerate(Y):
            h=HT.ray_cast(Vector((sg*.30,y,z)),Vector((-sg,0,0)))
            if h[0] and h[0].x*sg>.030: G[a,c]=h[0].x*sg
    K=~np.isnan(G); 
    for _ in range(3):                                                     # and not what's hanging off the edge of it
        M=np.full(G.shape,np.nan); 
        for a in range(G.shape[0]):
            for c in range(G.shape[1]):
                if K[a,c]: w=G[max(a-5,0):a+6,max(c-5,0):c+6][K[max(a-5,0):a+6,max(c-5,0):c+6]]; M[a,c]=np.median(w)
        K&=~(np.abs(G-M)>.0035)
    ZN=np.array([[zone(y,z,sg) for y in Y] for z in Z]); K&=~ZN; DL=ZN.copy()
    for _ in range(6): d2=DL.copy(); d2[1:]|=DL[:-1]; d2[:-1]|=DL[1:]; d2[:,1:]|=DL[:,:-1]; d2[:,:-1]|=DL[:,1:]; DL=d2
    MO=np.array([[min((q.y-y)**2+(q.z-z)**2 for q in MP if q.x*sg>.030)<.0055**2 or (y<EC[sg].y+.0025 and abs(z-EC[sg].z)<.0115) for y in Y] for z in Z]); DL&=~MO; U=ZN|(DL&~K); lab=np.zeros(G.shape,int); n=0                                      # each gap by itself, only those on her temple
    for a in range(G.shape[0]):
        for c in range(G.shape[1]):
            if U[a,c] and not lab[a,c]:
                n+=1; q=[(a,c)]; lab[a,c]=n
                while q:
                    e,f=q.pop()
                    for p,r in((e+1,f),(e-1,f),(e,f+1),(e,f-1)):
                        if 0<=p<G.shape[0] and 0<=r<G.shape[1] and U[p,r] and not lab[p,r]: lab[p,r]=n; q.append((p,r))
    sz=[(lab==k).sum() for k in range(n+1)]; print('gaps',sd,sorted(sz[1:])[::-1][:6]); use=np.zeros(G.shape,bool)
    for k in range(1,n+1):
        ys=np.where(lab==k)[1]; zs=np.where(lab==k)[0]
        if sz[k]>=6: use|=lab==k
    ed=np.zeros(G.shape,bool); ed[:,:3]=1                                      # past the front of her face there's nothing to fill
    idx=-np.ones(G.shape,int); W2=np.argwhere(use); idx[use]=np.arange(len(W2)); rows=[]; rhs=[]
    if len(W2):
        A=np.zeros((0,len(W2))); R_=[]; B_=[]
        def val(a,c): a=min(max(a,0),G.shape[0]-1); c=min(max(c,0),G.shape[1]-1); return a,c
        cells={(a,c) for a,c in W2}|{(a+p,c+r) for a,c in W2 for p,r in((1,0),(-1,0),(0,1),(0,-1)) if 0<=a+p<G.shape[0] and 0<=c+r<G.shape[1]}
        for a,c in cells:
            r=np.zeros(len(W2)); t=0.; okc=True
            for p,q,w in((0,0,-4.),(1,0,1.),(-1,0,1.),(0,1,1.),(0,-1,1.)):
                e,f=val(a+p,c+q)
                if idx[e,f]>=0: r[idx[e,f]]+=w
                elif K[e,f]: t-=w*G[e,f]
                else: okc=False
            if okc: R_.append(r); B_.append(t)
        for a,c in W2:                                                     # and it doesn't run away where there's nothing to hold it
            for p,q in((1,0),(-1,0),(0,1),(0,-1)):
                e,f=a+p,c+q
                if not(0<=e<G.shape[0] and 0<=f<G.shape[1]): continue
                r=np.zeros(len(W2)); r[idx[a,c]]=.12
                if idx[e,f]>=0: r[idx[e,f]]=-.12; t=0.
                elif K[e,f]: t=.12*G[e,f]
                else: continue
                R_.append(r); B_.append(t)
        R_=np.array(R_,np.float32); B_=np.array(B_,np.float32); print('sheet',R_.shape)
        X_=np.linalg.solve((R_.T@R_).astype(np.float64)+np.eye(len(W2))*1e-9,(R_.T@B_).astype(np.float64)); print('from',round(X_.min(),4),'to',round(X_.max(),4)); _=0; G[use]=X_
    show=use.copy()
    for _ in range(3): s2=show.copy(); s2[1:]|=show[:-1]; s2[:-1]|=show[1:]; s2[:,1:]|=show[:,:-1]; s2[:,:-1]|=show[:,1:]; show=s2&~np.isnan(G)&(use|K)&~MO
    n0=len(F_)
    def stray(f):
        c=(V[f[0]]+V[f[1]]+V[f[2]])/3
        if c.x*sg<.030 or c.z>1.6045: return False
        a=round((c.z-Z[0])/.001); k=round((c.y-Y[0])/.001)
        for i in f:                                                        # never take away what the new skin doesn't cover
            p=V[i]; e,g_=round((p.z-Z[0])/.001),round((p.y-Y[0])/.001)
            if not(0<=e<len(Z) and 0<=g_<len(Y) and show[e,g_]): return False
        return 0<=a<len(Z) and 0<=k<len(Y) and DL[a,k] and not np.isnan(G[a,k]) and not(-.0060<c.x*sg-G[a,k]<(.0005 if show[a,k] and use[max(a-2,0):a+3,max(k-2,0):k+3].any() else .0016))
    F_[:]=[q for q in F_ if not(q[1] in(IX['skin_head'],IX['hair_under'],IX['lid']) and stray(q[0]))]; HF[:]=[f for f in HF if not stray(f)]; print('scraps gone',n0-len(F_))
    vi_={}; x0_,y0_=spots[sd]; nf=0
    def pv(a,c):
        if (a,c) not in vi_:
            p=Vector((sg*(G[a,c]-(0 if use[a,c] else .00025)),Y[c],Z[a])); vi_[(a,c)]=vert(p,(0,0,0,1),headw(p)); DK[vi_[(a,c)]]=0.
        return vi_[(a,c)]
    uvp=lambda a,c:((x0_+20+c/(len(Y)-1)*(SQ-40))/4096,1-(y0_+20+(1-a/(len(Z)-1))*(SQ-40))/4096)
    for a in range(len(Z)-1):
        for c in range(len(Y)-1):
            if show[a:a+2,c:c+2].all():
                q=[(a,c),(a,c+1),(a+1,c+1),(a+1,c)]; q=q if sg>0 else q[::-1]
                for t in((0,1,2),(0,2,3)): F=[pv(*q[k]) for k in t]; face(F,'skin_head',[uvp(*q[k]) for k in t]); HF.append(F); nf+=1
    print('new skin',sd,nf)
HT=BVHTree.FromPolygons(V,HF)
def part(n,slot,wf,mats=None):
    o=ob(n); b=bmesh.new(); b.from_mesh(o.data); bmesh.ops.remove_doubles(b,verts=b.verts,dist=1e-6); u=b.loops.layers.uv.active; d={}
    for f in b.faces:
        for v in f.verts:
            if v not in d: p=X@v.co; d[v]=vert(p,(0,0,0,1),wf(p))
        face([d[v] for v in f.verts],(mats[f.material_index] if mats else slot),[tuple(l[u].uv) for l in f.loops] if u else None)
    b.free(); return list(d.values())
part('Upper Teeth','teeth',lambda p:{'head':1.}); part('Lower Teeth','teeth',lambda p:{'jaw':1.}); part('Tongue','tongue',lambda p:{'jaw':1.}); part('Mouth Interior','mouth',lambda p:headw(p,jawk(p) if p.y<-.07 else .5))
BONES['mask']=X@cen(ob('Surgical Mask').data); PAR['mask']='head'; mk=part('Surgical Mask','mask',lambda p:{'mask':1.},['mask','mask_edge','mask_edge'])
# ---------------------------------------------------------------- eyes that can turn: balls behind her lids
EY={}; ec=collections.Counter(); lidf=[f for f,k,_ in F_ if k==IX['lid']]; sk={i for f,k,_ in F_ if k==IX['skin_head'] for i in f}; rim=[i for i in {i for f in lidf for i in f} if i in sk]
for s,sg in(('l',1),('r',-1)):
    P=[V[i] for i in rim if V[i].x*sg>0]; lo=Vector([min(p[k] for p in P) for k in range(3)]); hi=Vector([max(p[k] for p in P) for k in range(3)]); hw=max(math.hypot(p.x-(lo.x+hi.x)/2,p.z-(lo.z+hi.z)/2) for p in P); print('lids',s,len(P),'half width',round(hw,4),'height',round(hi.z-lo.z,4)); EY[s]=((lo+hi)/2,hw,P)
r=max(EY['l'][1],EY['r'][1])*.93; print('ball',round(r,4))
for s in 'lr':
    m0,_,P=EY[s]; cy=max(p.y+math.sqrt(max(r*r-(p.x-m0.x)**2-(p.z-m0.z)**2,0)) for p in P)+.0013; ce=Vector((m0.x,cy,m0.z)); EY[s]=(ce,r); BONES['eye_'+s]=ce; PAR['eye_'+s]='head'; W_={'eye_'+s:1.}; n,m=48,40; pole=vert(ce+Vector((0,-r*1.012,0)),(0,0,0,1),W_); rows=[]
    for i in range(1,m+1):
        a=pi*.345*i/m; bul=1+.012*smooth(.36,.0,a); rows.append([vert(ce+Vector((math.sin(a)*math.cos(2*pi*k/n),-math.cos(a),math.sin(a)*math.sin(2*pi*k/n)))*r*bul,(0,0,0,1),W_) for k in range(n)])
    U=lambda i,k:(.5+.215625*(i/m)*math.cos(2*pi*k/n),.5+.215625*(i/m)*math.sin(2*pi*k/n))
    for k in range(n): face((pole,rows[0][k],rows[0][(k+1)%n]),'eye',[(.5,.5),U(1,k),U(1,k+1)])
    for i in range(m-1):
        for k in range(n): face((rows[i+1][k],rows[i+1][(k+1)%n],rows[i][(k+1)%n],rows[i][k]),'eye',[U(i+2,k),U(i+2,k+1),U(i+1,k+1),U(i+1,k)])
exec(open('/home/claude/bunny/hair.py').read())
# ---------------------------------------------------------------- one mesh, centimetres
bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene; sc.unit_settings.scale_length=.01; me=bpy.data.meshes.new('Smile'); me.from_pydata([p*100 for p in V],[],[f[0] for f in F_])
for s in SLOTS: me.materials.append(bpy.data.materials.new(s))
me.polygons.foreach_set('material_index',[f[1] for f in F_]); me.polygons.foreach_set('use_smooth',[True]*len(F_)); u=me.uv_layers.new(name='DiffuseUV'); u.data.foreach_set('uv',[c for f in F_ for q in f[2] for c in q]); c=me.color_attributes.new('Col','FLOAT_COLOR','POINT'); c.data.foreach_set('color',[x for q in C_ for x in q]); me.color_attributes.active_color=c; me.update()
for i,f in enumerate(F_):
    if f[1]==IX['steel']: me.polygons[i].use_smooth=False
o=bpy.data.objects.new('SKM_AH_Smile',me); sc.collection.objects.link(o); ad=bpy.data.armatures.new('root'); ar=bpy.data.objects.new('root',ad); sc.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT'); order=[]
def add(k):
    if k in order: return
    if PAR.get(k): add(PAR[k])
    order.append(k)
[add(k) for k in BONES]
for k in order: b=ad.edit_bones.new(k); b.head=BONES[k]*100; b.tail=b.head+Vector((0,0,2.)); b.parent=ad.edit_bones.get(PAR[k]) if PAR.get(k) else None
bpy.ops.object.mode_set(mode='OBJECT'); G={k:o.vertex_groups.new(name=k) for k in order}
for i,d in enumerate(WT):
    d=sorted(d.items(),key=lambda q:-q[1])[:8]; t=sum(w for _,w in d) or 1
    for k,w in d: G[k].add([i],w/t,'REPLACE')
    if not d: G['head'].add([i],1.,'REPLACE')
o.parent=ar; md=o.modifiers.new('Armature','ARMATURE'); md.object=ar; cn=collections.Counter()
for f in F_: cn[SLOTS[f[1]]]+=len(f[0])-2
json.dump(PJ+[MOUTHP],open('/tmp/patch.json','w')); print('verts',len(V),'tris',sum(cn.values()),dict(cn),'bones',len(order)); bpy.ops.wm.save_as_mainfile(filepath='/tmp/v2.blend')
if len(sys.argv)>1: bpy.ops.object.select_all(action='SELECT'); bpy.ops.export_scene.fbx(filepath=sys.argv[1],use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',colors_type='LINEAR',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False,apply_unit_scale=True)
