"""thin2.py Name:tris ...   in/Name.glb (millions of triangles) -> light/Name.glb, without ever having all of it in Blender. meshoptimizer keeps the seams"""
import os as _o; FLAGS=int(_o.environ.get('FL','0'))
import sys,json,struct,os,numpy as np,meshoptimizer as mo,gc
os.makedirs('light',exist_ok=True); CT={5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}; NC=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4)
import ctypes as C
from meshoptimizer._loader import lib as L_ 
f_=L_.meshopt_simplifyWithAttributes; f_.argtypes=None; f_.restype=C.c_size_t
def simp(out,I,P,at,w,t,err):
    q=lambda x:x.ctypes.data_as(C.c_void_p); z=C.c_size_t
    return f_(q(out),q(I),z(len(I)),q(P),z(len(P)),z(12),q(at),z(at.shape[1]*4),q(w),z(at.shape[1]),None,z(t),C.c_float(1.),C.c_uint(FLAGS),q(err))
for a in sys.argv[1:]:
    n,t=a.split(':'); t=int(t); D=np.memmap('in/%s.glb'%n,np.uint8,'r'); jl=struct.unpack('<I',D[12:16].tobytes())[0]; J=json.loads(D[20:20+jl].tobytes()); B=D[20+jl+8:]
    def acc(i):
        c=J['accessors'][i]; v=J['bufferViews'][c['bufferView']]; o=v.get('byteOffset',0)+c.get('byteOffset',0); k=NC[c['type']]; dt=np.dtype(CT[c['componentType']]); st=v.get('byteStride',dt.itemsize*k)
        if st==dt.itemsize*k: return np.frombuffer(B[o:o+c['count']*st].tobytes(),dt).reshape(-1,k)
        return np.lib.stride_tricks.as_strided(B[o:].view(np.uint8),(c['count'],st))[:,:dt.itemsize*k].copy().view(dt).reshape(-1,k)
    ms=J['meshes']; assert len(ms)==1 and len(ms[0]['primitives'])==1,(len(ms),[len(m['primitives']) for m in ms]); p=ms[0]['primitives'][0]; print(n,p.keys(),J.get('extensionsUsed'),[ (i.get('mimeType')) for i in J.get('images',[])],J['nodes'],flush=True)
    P=acc(p['attributes']['POSITION']).astype(np.float32); U=acc(p['attributes']['TEXCOORD_0']).astype(np.float32); Nn=acc(p['attributes']['NORMAL']).astype(np.float32) if 'NORMAL' in p['attributes'] else None; I=acc(p['indices']).ravel().astype(np.uint32)
    at=np.concatenate([U*1.0]+([Nn*.25] if Nn is not None else []),1).astype(np.float32).copy(); w=np.array([1.,1.]+([.5]*3 if Nn is not None else []),np.float32); out=np.zeros(len(I),np.uint32); err=np.zeros(1,np.float32)
    k=simp(out,I.copy(),P.copy(),at,w,t*3,err) ; I2=out[:k]; print(n,len(I)//3,'->',k//3,'err',err,flush=True)
    if k//3>t*1.5: out2=np.zeros(k,np.uint32); k2=simp(out2,I2.copy(),P.copy(),at,w*.1,t*3,err); I2=out2[:k2]; print('again',k2//3)
    us,inv=np.unique(I2,return_inverse=True); P,U=P[us],U[us]; Nn=Nn[us] if Nn is not None else None; I2=inv.astype(np.uint32).ravel()
    bl=[]; bv=[]
    def put(x):
        b=x.tobytes(); b+=b'\0'*(-len(b)%4); bv.append(dict(buffer=0,byteOffset=sum(map(len,bl)),byteLength=len(b))); bl.append(b); return len(bv)-1
    A=[dict(bufferView=put(P),componentType=5126,count=len(P),type='VEC3',min=P.min(0).tolist(),max=P.max(0).tolist()),dict(bufferView=put(U),componentType=5126,count=len(U),type='VEC2'),dict(bufferView=put(I2),componentType=5125,count=len(I2),type='SCALAR')]; at_=dict(POSITION=0,TEXCOORD_0=1)
    if Nn is not None: A.append(dict(bufferView=put(Nn),componentType=5126,count=len(Nn),type='VEC3')); at_['NORMAL']=3
    for im in J.get('images',[]):
        v=J['bufferViews'][im['bufferView']]; im['bufferView']=put(np.frombuffer(B[v['byteOffset']:v['byteOffset']+v['byteLength']].tobytes(),np.uint8))
    p['attributes']=at_; p['indices']=2; J['accessors']=A; J['bufferViews']=bv; b=b''.join(bl); J['buffers']=[dict(byteLength=len(b))]; J.pop('animations',None); js=json.dumps(J).encode(); js+=b' '*(-len(js)%4)
    open('light/%s.glb'%n,'wb').write(struct.pack('<III',0x46546C67,2,28+len(js)+len(b))+struct.pack('<II',len(js),0x4E4F534A)+js+struct.pack('<II',len(b),0x4E4942)+b); print(n,'ok',len(P),round(len(b)/1e6),'MB',flush=True); del D,B; gc.collect()
