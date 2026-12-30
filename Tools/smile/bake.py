import cv2,numpy as np,ctypes as C,json,sys
L=C.CDLL('/home/claude/bunny/bake.so'); N=4096; P=lambda a:a.ctypes.data_as(C.c_void_p); T='/home/claude/bunny/tex/'
rd=lambda n:cv2.cvtColor(cv2.resize(cv2.imread(T+n+'.png'),(N,N),interpolation=cv2.INTER_LINEAR),cv2.COLOR_BGR2RGB).copy()
wr=lambda n,a,s=N:cv2.imwrite(T+n+'_new.png',cv2.cvtColor(a if s==N else cv2.resize(a,(s,s),interpolation=cv2.INTER_AREA),cv2.COLOR_RGB2BGR))
J=json.load(open('/tmp/joints.json'))
def pos(k): t=np.fromfile('/tmp/tri_%s.bin'%k,np.float32).reshape(-1,15).copy(); p=np.zeros((N,N,4),np.float32); L.raster(P(t),len(t),P(p)); print(k,'covered',(p[...,3]>0).mean()); return p,t
out=lambda:[np.zeros((N,N,3),np.uint8) for _ in range(3)]
if 'head' in sys.argv:
    p,t=pos('skin_head'); e=np.array(J['eye_l'],np.float32)
    # the rim of the mouth: where the skin ends, low on her face
    q=json.load(open('/tmp/patch.json')); m=np.unique(np.round(np.array(q[3],np.float32),4),axis=0)[::3].copy(); print('mouth pts',len(m))
    bc,nm=rd('head_bc'),rd('head_n')
    for x,y in q[:2]: bc[y:y+q[2],x:x+q[2]]=231; nm[y:y+q[2],x:x+q[2]]=(128,128,255)
    b,n,o=out(); L.skin(P(p),P(bc),P(nm),P(rd('head_orm')),P(m),len(m),P(e),P(b),P(n),P(o)); wr('head_bc',b); wr('head_n',n); wr('head_orm',o,2048)
if 'body' in sys.argv:
    p,t=pos('suit'); bc=rd('body_bc'); lum=cv2.cvtColor(bc,cv2.COLOR_RGB2GRAY); lite=((lum>118)*255).astype(np.uint8); k=cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(15,15)); k2=cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(9,9)); lite=cv2.morphologyEx(cv2.morphologyEx(lite,cv2.MORPH_OPEN,k),cv2.MORPH_CLOSE,k2)
    h=np.array(J['hand_l']); j=[J['hand_l'],J['middle_01_l']]; d=(np.array(J['middle_01_l'])-h); d/=np.linalg.norm(d)
    for a,b in(('index','middle'),('middle','ring'),('ring','pinky')): q=(np.array(J[a+'_01_l'])+np.array(J[b+'_01_l']))/2+d*.002; e=h+(q-h)*.42; q[1]+=.012; e[1]+=.014; j+=[e.tolist(),q.tolist()]
    j=np.array(j,np.float32); b,n,o=out(); L.suit(P(p),P(bc),P(rd('body_n')),P(rd('body_orm')),P(lite.copy()),P(j),P(b),P(n),P(o)); wr('body_bc',b); wr('body_n',n); wr('body_orm',o,2048)
