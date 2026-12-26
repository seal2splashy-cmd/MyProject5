from shader_shim import *
r=np.load('/home/claude/bake/raster_4096.npz'); c=r['cov']>0; P=r['pos'][c].astype(np.float32); N=-r['nrm'][c]; N/=np.linalg.norm(N,axis=1,keepdims=True)
lin=lambda x:(x/255.)**2.2
husk=lin(cv2.imread('/home/claude/husk/T_Husk_BC_AH.png')[c][:,::-1].astype(np.float32))*np.array([.80,1.04,1.24]); mine=lin(cv2.imread('/home/claude/bake/out/T_Body_BC_AH.png')[c][:,::-1].astype(np.float32))*np.array([.62,.70,.70])
def near(q): k=np.argmin(((P-q)**2).sum(1)); return P[k],N[k]
def render(alb,ov,cen,nv,half,K,name,upv=(0,0,1)):
    nv=np.array(nv,float); nv/=np.linalg.norm(nv); up=np.array(upv,float); up-=nv*(up@nv); up/=np.linalg.norm(up); rt=np.cross(up,nv); d=P-cen; x=d@rt; y=d@up; z=d@nv
    m=(np.abs(x)<half)&(np.abs(y)<half)&(N@nv>.05)&(z>-14); S=int(2*half*K); img=np.zeros((S,S,3),np.float32); o=np.argsort(z[m]); a=ov[m][:,3:]; C=alb[m]*(1-a)+ov[m][:,:3]*a
    l=.25+.95*np.clip(N[m]@(nv*.75+up*.5+rt*-.4),0,1); C=C*l[:,None]; img[((half-y[m])*K).astype(int)[o],((x[m]+half)*K).astype(int)[o]]=C[o]
    g=img.sum(-1)==0; 
    for _ in range(3): b=cv2.dilate(img,np.ones((3,3))); img[g]=b[g]; g=img.sum(-1)==0
    cv2.imwrite(name,(np.clip(img*2.1,0,1)**(1/2.2)*255)[...,::-1].astype(np.uint8)); return cv2.imread(name)
ch,cn=near([5,14,122]); bl,bn=near([-6,14,112]); br,rn=near([8,12,105]); sh,sn=near([-8,12,128])
ws=[wound(ch,cn,[-.8,0,-.6],7,.6,20),wound(bl,bn,[1,0,0],-.5,.5,14,.5,seed=5),wound(br,rn,[1,0,0],-4.5,-.9),wound(sh,sn,[.7,0,.7],1.6,.5,8,1.,seed=7),wound(near([9,12,132])[0],near([9,12,132])[1],[1,0,.1],4,.25,8,.3,seed=2)]
A=render(husk,apply(P,ws),np.array([0,8,119]),(0,1,0),17,26,'a.png')
# claw on the left forearm, seen from above the thumb side
E,Wr=np.array([34,-1.4,114.5]),np.array([47.1,14.6,98.8]); ax=(Wr-E)/np.linalg.norm(Wr-E); out=np.array([.75,.1,.65]); out-=ax*(out@ax); out/=np.linalg.norm(out); mid=E+(Wr-E)*.55
ov=ax*np.cos(.55)+np.cross(out,ax)*np.sin(.55); side=np.cross(out,ov); cl=[wound(mid+out*4+side*1.35*k+ov*.5*k,out,ov+side*.04*k,3.3*(1.15 if k==0 else 1),.17,4+k,.6,seed=3+k*1.7) for k in (-1,0,1)]
B=render(mine,apply(P,cl,0.),mid,out,9,48,'b.png',upv=-ax)
cv2.imwrite('ab.jpg',np.hstack([cv2.resize(A,(864,864)),B]))
