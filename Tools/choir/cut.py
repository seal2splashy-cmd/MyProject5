import numpy as np,meshoptimizer as mo,sys,time,ctypes as C
from meshoptimizer import simplifier as Q
f=Q.lib.meshopt_simplifyWithAttributes; f.restype=C.c_size_t; up,fp=C.POINTER(C.c_uint),C.POINTER(C.c_float); f.argtypes=[up,up,C.c_size_t,fp,C.c_size_t,C.c_size_t,fp,C.c_size_t,fp,C.c_size_t,C.POINTER(C.c_ubyte),C.c_size_t,C.c_float,C.c_uint,fp]
"""*_hi.npz -> *_lo.npz: metres, feet on 0, she/it faces -Y (Blender), Z up"""
S=dict(v=(2.45,340000),b=(2.60,380000),l=(1.48,320000))
for n in sys.argv[1:] or 'vbl':
    t=time.time(); d=np.load(n+'_hi.npz'); P=d['P'].astype(np.float32); N=d['N'].astype(np.float32); U=d['U'].astype(np.float32); I=d['I']; P=np.stack([P[:,0],-P[:,2],P[:,1]],1); N=np.stack([N[:,0],-N[:,2],N[:,1]],1); h,tri=S[n]; k=h/np.ptp(P[:,2]); P*=k; P[:,2]-=P[:,2].min(); P[:,:2]-=(P[:,:2].max(0)+P[:,:2].min(0))/2
    np.savez(n+'_m.npz',P=P,N=N,U=U,I=I)
    out=np.zeros_like(I); A=np.concatenate([N,U*4],1).astype(np.float32).copy(order='C'); e=np.zeros(1,np.float32)
    c=mo.simplify_with_attributes(out,I,P.copy(order='C'),A,np.array([.25,.25,.25,.3,.3],np.float32),None,target_index_count=tri*3,target_error=.02,options=0,result_error=e) if True else 0
    J=out[:c]; u,inv=np.unique(J,return_inverse=True); print(n,'tris',len(I)//3,'->',c//3,'verts',len(u),'err',e,'%.0fs'%(time.time()-t),P[u].min(0).round(3),P[u].max(0).round(3)); np.savez(n+'_lo.npz',P=P[u],N=N[u],U=U[u],I=inv.astype(np.uint32).reshape(-1,3))
