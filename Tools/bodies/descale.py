"""descale.py - some of them came covered in little scales, all the same size, in the colour and in the bumps. This takes them off. Blender's Python (bpy), numpy, scipy, Pillow.
    python descale.py <folder with archive/ lockdown/ bodies/ in it> [name ...]        after masks.py
What's smaller than a wrinkle goes, what's bigger stays where it was (rolling guidance, Zhang et al. 2014), and nothing's mixed across a seam. Eyes and teeth are left alone.
Writes bodies/T_<name>_bc.jpg and _n.jpg; bodies_ue59.py uses those instead of the ones they came with, and puts pores where the scales were."""
import bpy, glob, os, sys, numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import uniform_filter, find_objects, binary_dilation, binary_erosion, gaussian_filter as gf, distance_transform_edt as edt
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
D=os.path.join(sys.argv[1],''); NN=2048
# whose, how much of what isn't skin gets it too, how much of the skin stays as it was, how big the scales are (3 unless it says)
WHO=dict(Announcer=('lockdown',1.,.02,5),Zero=('lockdown',1.,.02,5),Warden=('lockdown',.75,.06),VisitorM=('lockdown',.75,.10),VisitorW=('lockdown',.75,.14),LookerM=('lockdown',1.,.08),LookerW=('lockdown',1.,.10),LookerE=('lockdown',1.,.08),Hush=('archive',1.,.18),Rawhead=('archive',1.,.10),Caller=('archive',1.,.10),Borrowed=('archive',.75,.10),Shuck=('archive',1.,.0,5))
EYES=dict(VisitorM=(.36,.10),VisitorW=(.36,.10),Borrowed=(.44,.12),LookerM=(.42,.09),LookerW=(.46,.08),Rawhead=(.15,.07))                    # how white, and how little colour. Nobody else has got any
KEEP=dict(Announcer=(0.,-.02,.180,.070))                                      # his mouth: from the head bone (m), and how big
def raster(f):
    """which island, and where on the body"""
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=f); im=Image.new('I',(NN,NN),0); dr=ImageDraw.Draw(im); tr=Image.new('I',(NN,NN),0); d2=ImageDraw.Draw(tr); base=1; C=[np.zeros((1,3))]; nt=1
    head=next((o.matrix_world@b.head for o in bpy.data.objects if o.type=='ARMATURE' for b in o.pose.bones if b.name.lower() in ('head','mixamorig:head')),None)
    for ob in bpy.data.objects:
        if ob.type!='MESH': continue
        m=ob.data; m.calc_loop_triangles(); n=len(m.loop_triangles); l=np.empty(n*3,int); m.loop_triangles.foreach_get('loops',l); vi=np.empty(len(m.loops),int); m.loops.foreach_get('vertex_index',vi); uv=np.empty(len(m.loops)*2); m.uv_layers.active.data.foreach_get('uv',uv); uv=uv.reshape(-1,2)
        co=np.empty(len(m.vertices)*3); m.vertices.foreach_get('co',co); W=np.array(ob.matrix_world); co=co.reshape(-1,3)@W[:3,:3].T+W[:3,3]; C.append(co[vi[l]].reshape(-1,3,3).mean(1))
        k=np.stack([vi,np.round(uv[:,0]*20000).astype(int),np.round(uv[:,1]*20000).astype(int)],1); _,w=np.unique(k,axis=0,return_inverse=True); w=w.ravel(); t=w[l].reshape(-1,3); c=t.max()+1; e=np.concatenate([t[:,[0,1]],t[:,[1,2]]]); N,lab=connected_components(coo_matrix((np.ones(len(e)),(e[:,0],e[:,1])),shape=(c,c)),directed=False)
        P=uv[l].reshape(-1,3,2)*[NN,-NN]+[0,NN]
        for i,(p,q) in enumerate(zip(P,lab[t[:,0]]+base)): v=[tuple(p[0]),tuple(p[1]),tuple(p[2])]; dr.polygon(v,fill=int(q)); d2.polygon(v,fill=nt+i)
        base+=N; nt+=n
    return np.asarray(im),np.concatenate(C)[np.asarray(tr)],head
def smooth(I,m,r0=3,r=5,eps=2.5e-4,it=4):
    m=m.astype(np.float32); k=lambda a,q,n: uniform_filter(a*m,size=q,mode='constant')/n
    n0=np.maximum(uniform_filter(m,size=2*r0+1,mode='constant'),1e-4); J=np.stack([k(k(I[...,c],2*r0+1,n0),2*r0+1,n0) for c in range(3)],-1); s=2*r+1; n=np.maximum(uniform_filter(m,size=s,mode='constant'),1e-4)
    for _ in range(it):
        G=J@np.array([.35,.5,.15],np.float32); mg=k(G,s,n); vg=k(G*G,s,n)-mg*mg
        for c in range(3): mi=k(I[...,c],s,n); a=(k(G*I[...,c],s,n)-mg*mi)/(vg+eps); J[...,c]=k(a,s,n)*G+k(mi-a*mg,s,n)
    return J
def eyes(J,n,P,head):
    """white, and no colour in it"""
    l=np.where(J<=.04045,J/12.92,((np.clip(J,0,1)+.055)/1.055)**2.4); y=l@np.array([.2126,.7152,.0722]); c=J.max(-1)-J.min(-1); return gf(binary_dilation(binary_erosion((y>EYES[n][0])&(c<EYES[n][1])&(head is None or np.linalg.norm(P-np.array(head)-[0,0,.08],axis=-1)<.20),iterations=2),iterations=11).astype(np.float32),1.5) if n in EYES else 0.
def go(n):
    d,rest,left,big=(WHO[n]+(3,))[:4]; one=lambda k: glob.glob(D+d+'/T_%s_%s.*'%(n,k))[0]; L,P,head=raster(D+d+'/SKM_AH_%s_%s.fbx'%(dict(archive='A',lockdown='L')[d],n)); B=Image.open(one('bc')).convert('RGB'); N=Image.open(one('n')).convert('RGB'); S=B.size[0]
    b=np.asarray(B.resize((NN,NN),Image.LANCZOS),np.float32)/255; q=np.asarray(N.resize((NN,NN),Image.LANCZOS),np.float32)/127.5-1; ob=b.copy(); oq=q[...,:2].copy(); done=np.zeros((NN,NN),bool)
    for i,s in enumerate(find_objects(L)):
        if s is None: continue
        s=tuple(slice(max(0,k.start-2),min(NN,k.stop+2)) for k in s); m=L[s]==i+1; ob[s]=np.where(m[...,None],smooth(b[s],m,big,big+2),ob[s]); w=m.astype(np.float32); z=np.maximum(uniform_filter(w,size=2*big-1,mode='constant'),1e-4); done[s]|=m
        for c in (0,1): a=uniform_filter(q[s][...,c]*w,size=2*big-1,mode='constant')/z*w; oq[s][...,c]=np.where(m,uniform_filter(a,size=2*big-1,mode='constant')/z,oq[s][...,c])
    e=edt(~done,return_distances=False,return_indices=True); ob=ob[e[0],e[1]]; oq=oq[e[0],e[1]]                              # round the outside: whatever's nearest, or the small copies let the old edge back in
    k=np.asarray(Image.open(D+'bodies/T_%s_orm.jpg'%n).resize((NN,NN),Image.BICUBIC),np.float32)[...,2]/255; k=(rest+(1-rest)*np.clip(k*1.25,0,1))*(1-left)*(1-eyes(ob,n,P,head))
    if n in KEEP and head is not None: x,y,z,r=KEEP[n]; f=P[(np.linalg.norm(P-np.array(head)-[0,0,z],axis=-1)<.25)&done][:,1].min(); k=k*np.clip((np.linalg.norm((P-[head[0]+x,f-y,head[2]+z])/[1.,1.,.55],axis=-1)-r)/.015,0,1)
    up=lambda a: np.stack([np.asarray(Image.fromarray(a[...,c].astype(np.float32),mode='F').resize((S,S),Image.BICUBIC)) for c in range(a.shape[-1])],-1); k=up(k[...,None]).clip(0,1)
    o=np.asarray(B,np.float32)/255; Image.fromarray(((o*(1-k)+up(ob)*k).clip(0,1)*255+.5).astype(np.uint8)).save(D+'bodies/T_%s_bc.jpg'%n,quality=93,subsampling=0)
    o=np.asarray(N,np.float32)[...,:2]/127.5-1; o=o*(1-k)+up(oq)*1.25*k; z=np.sqrt(np.clip(1-(o**2).sum(-1),.05,1)); Image.fromarray(((np.concatenate([o,z[...,None]],-1)*.5+.5).clip(0,1)*255+.5).astype(np.uint8)).save(D+'bodies/T_%s_n.jpg'%n,quality=95,subsampling=0); print(n,flush=True)
for n in sys.argv[2:] or WHO: go(n)
