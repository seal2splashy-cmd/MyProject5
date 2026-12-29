"""masks.py - which of somebody is skin, and where the creases are. Blender's Python (bpy), numpy, scipy, Pillow.
    python masks.py <folder with people/ farm/ archive/ lockdown/ in it> [name ...]
Reads T_<name>_bc, _n, _orm and the bodies' own uvs, none of which are in the repo, and writes bodies/T_<name>_orm.jpg: red creases (half = flat), green as rough as it was, blue skin.
For the ones with scales: this, then descale.py, then this again. Skin's told by its colour (R: one rule each). The creases come out of the bumps, and stop short of the seams or you'd see every one of them."""
import bpy, glob, os, sys, numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter as gf, median_filter, distance_transform_edt as edt
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
D=os.path.join(sys.argv[1],''); O=D+'bodies/'; NN=2048; os.makedirs(O,exist_ok=True)
def lab(im):
    a=np.asarray(im.convert('RGB'),np.float32)/255; l=np.where(a<=.04045,a/12.92,((a+.055)/1.055)**2.4); M=np.array([[.4124,.3576,.1805],[.2126,.7152,.0722],[.0193,.1192,.9505]]); x=l@M.T/np.array([.9505,1.,1.089]); f=np.where(x>.008856,np.cbrt(np.maximum(x,1e-9)),7.787*x+16/116); return (116*f[...,1]-16).astype(np.float32),(500*(f[...,0]-f[...,1])).astype(np.float32),(200*(f[...,1]-f[...,2])).astype(np.float32)
s=lambda x,e,w: 1/(1+np.exp(-(x-e)/w))
R=dict(A_Knocker=lambda L,a,b,v: s(L,42,2), Extra=lambda L,a,b,v: s(a,6,.7), Red_or_Blue=lambda L,a,b,v: s(a,10,.8)*s(L,30,1.5), Res_Crooked_Arm=lambda L,a,b,v: s(-b,-9.5,.7), Res_Third_Hand=lambda L,a,b,v: s(a,2.4,.3)*s(L,27,1.5), Res_Two_Sleepers=lambda L,a,b,v: s(-a,-8.1,.35)*s(L,24,1.5),
 The_Drowned=lambda L,a,b,v: s(b,1.6,.5)*s(L,33,1.5), The_Lodger=lambda L,a,b,v: s(a,7.2,.4)*s(L,40,1.5)*s(-v,-4.6,.3), Bloom=lambda L,a,b,v: s(a,5.2,.6), Redcap=lambda L,a,b,v: s(a,8.6,.5)*s(L,41,1.5), Starved=lambda L,a,b,v: s(b,2.4,.6), Borrowed=lambda L,a,b,v: s(a,6.,.6)*s(L,30,1.5),
 Caller=lambda L,a,b,v: s(L,28,2), Rawhead=lambda L,a,b,v: .9*s(L,21,1.5), Announcer=lambda L,a,b,v: np.maximum(s(b,11.6,.5),s(a,6.6,.4))*s(L,25,2), LookerE=lambda L,a,b,v: s(a,4.,.5), LookerM=lambda L,a,b,v: s(a,4.3,.5), LookerW=lambda L,a,b,v: s(a,4.2,.5), VisitorM=lambda L,a,b,v: s(L,38,1.2), VisitorW=lambda L,a,b,v: s(a,3.9,.35)*s(L,33,1.2), Warden=lambda L,a,b,v: s(a,4.3,.5)*s(L,36,1.5),
 Zero=lambda L,a,b,v: s(a,4.6,.6)*.9+.1, Flock=lambda L,a,b,v: L*0+1, Orchard=lambda L,a,b,v: L*0+1, Hush=lambda L,a,b,v: L*0+1, Behind=lambda L,a,b,v: L*0+1, Shuck=lambda L,a,b,v: L*0, Omen=lambda L,a,b,v: L*0)
def fbx(d,n):
    if d=='people': n=n.replace('Res_','Resident_') if n.startswith('Res_') else n; return D+d+'/SKM_AH_Q_%s.fbx'%n
    return D+d+'/SKM_AH_%s_%s.fbx'%(dict(farm='F',archive='A',lockdown='L')[d],n)
def ids(f):
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=f); im=Image.new('I',(NN,NN),0); dr=ImageDraw.Draw(im); base=1
    for ob in bpy.data.objects:
        if ob.type!='MESH': continue
        m=ob.data; m.calc_loop_triangles(); n=len(m.loop_triangles); l=np.empty(n*3,int); m.loop_triangles.foreach_get('loops',l); vi=np.empty(len(m.loops),int); m.loops.foreach_get('vertex_index',vi); uv=np.empty(len(m.loops)*2); m.uv_layers.active.data.foreach_get('uv',uv); uv=uv.reshape(-1,2)
        k=np.stack([vi,np.round(uv[:,0]*20000).astype(int),np.round(uv[:,1]*20000).astype(int)],1); _,w=np.unique(k,axis=0,return_inverse=True); w=w.ravel(); t=w[l].reshape(-1,3); c=t.max()+1; e=np.concatenate([t[:,[0,1]],t[:,[1,2]]]); N,lab=connected_components(coo_matrix((np.ones(len(e)),(e[:,0],e[:,1])),shape=(c,c)),directed=False)
        P=uv[l].reshape(-1,3,2)*[NN,-NN]+[0,NN]; T=lab[t[:,0]]+base
        for p,q in zip(P,T): dr.polygon([tuple(p[0]),tuple(p[1]),tuple(p[2])],fill=int(q))
        base+=N
    return np.asarray(im)
def skin(n,bc):
    im=Image.open(bc).convert('RGB').resize((NN,NN),Image.LANCZOS); L,a,b=[gf(q,1.6) for q in lab(im)]; v=gf(np.abs(L-gf(L,6)),12)*1.6; m=median_filter(np.clip(R[n](L,a,b,v),0,1)[::2,::2],7); return np.asarray(Image.fromarray((gf(m,.8)*255).astype(np.uint8)).resize((NN,NN),Image.BILINEAR))
def creases(f,bumps):
    I=ids(f); edge=(I==0)
    for ax in (0,1):
        for s in (1,-1): edge|=(np.roll(I,s,ax)!=I)
    dist=edt(~edge); N=np.asarray(Image.open(bumps).convert('RGB').resize((NN,NN),Image.LANCZOS),np.float32)/127.5-1; x,y=N[...,0],N[...,1]; c=0
    for s,k in ((1.2,1.),(3.5,2.2),(8.,4.)):
        gx,gy=gf(x,s),gf(y,s); q=((np.roll(gx,-1,1)-np.roll(gx,1,1))-(np.roll(gy,-1,0)-np.roll(gy,1,0)))*.5*k; w=np.clip((dist-s*1.2)/(s*1.6),0,1); c=c+q*w*w*(3-2*w)
    return ((.5+np.clip(c/max(np.percentile(np.abs(c[dist>3]),93),.026)*.30,-.5,.5))*255).astype(np.uint8)
for d in ('people','farm','archive','lockdown'):
    for f in sorted(glob.glob(D+d+'/T_*_orm.*')):
        n=os.path.basename(f)[2:].rsplit('_orm',1)[0]
        if n not in R or (len(sys.argv)>2 and n not in sys.argv[2:]): continue
        one=lambda k: glob.glob(D+d+'/T_%s_%s.*'%(n,k))[0]; q=np.asarray(Image.open(f).convert('RGB').resize((NN,NN),Image.LANCZOS)).copy(); q[...,2]=skin(n,one('bc')); b=O+'T_%s_n.jpg'%n; q[...,0]=creases(fbx(d,n),b if os.path.exists(b) else one('n'))
        Image.fromarray(q).save(O+'T_%s_orm.jpg'%n,quality=94,subsampling=0); print('%-18s skin %.0f%%'%(n,100*(q[...,2]/255).mean()),flush=True)
