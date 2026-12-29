import sys,json,struct,numpy as np,meshoptimizer as mo,ctypes as C,os
from meshoptimizer._loader import lib as L_
os.makedirs('mid',exist_ok=True); name,t=sys.argv[1].split(':'); t=int(t); D=np.memmap('in/%s.glb'%name,np.uint8,'r'); jl=struct.unpack('<I',D[12:16].tobytes())[0]; J=json.loads(D[20:20+jl].tobytes()); B=D[28+jl:]
def acc(i):
    c=J['accessors'][i]; v=J['bufferViews'][c['bufferView']]; o=v.get('byteOffset',0)+c.get('byteOffset',0); k=dict(SCALAR=1,VEC2=2,VEC3=3)[c['type']]; return np.frombuffer(B[o:o+c['count']*k*4].tobytes(),{5125:'<u4',5126:'<f4'}[c['componentType']]).reshape(-1,k)
p=J['meshes'][0]['primitives'][0]; P=acc(p['attributes']['POSITION']); I=acc(p['indices']).ravel(); q,inv=np.unique(P,axis=0,return_inverse=True); I2=inv.ravel()[I].astype(np.uint32); q=q.astype(np.float32).copy()
f=L_.meshopt_simplify; f.argtypes=None; f.restype=C.c_size_t; out=np.zeros(len(I2),np.uint32); err=np.zeros(1,np.float32); a=lambda x:x.ctypes.data_as(C.c_void_p); z=C.c_size_t
k=f(a(out),a(I2),z(len(I2)),a(q),z(len(q)),z(12),z(t*3),C.c_float(1.),C.c_uint(8),a(err)); T=out[:k].reshape(-1,3); us,iv=np.unique(T,return_inverse=True); np.savez('mid/%s_w.npz'%name,v=q[us],t=iv.reshape(-1,3).astype(np.int32)); print(name,len(I2)//3,'->',k//3,err)
