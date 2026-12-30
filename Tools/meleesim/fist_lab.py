# fist_lab.py - pose the Operator's right hand as a fist, joint by joint about its REAL joint axes, measure thumb/finger
# contact on the skin, render it from the sides that matter.
import json, math, sys
import numpy as np
import grip_sim as G
from grip_sim import rot, unit, B
SK={b['name']:b for b in json.load(open(G.os.path.join(G.ROOT,'Saved','dev','skeleton_operator.json')))}
def qm(q):
    x,y,z,w=q; return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
def cs(n):
    M=np.eye(3)
    chain=[]
    while n in SK: chain.append(n); n=SK[n]['parent']
    for k in reversed(chain): M=M@qm(SK[k]['q'])
    return M
R=G.Rig('r'); H=R.H0
X=unit(R.Mid1-H); Z=R.palmar; Y=np.cross(Z,X); Y=unit(Y)            # X to the knuckles, Z out of the palm, Y across
if Y@(B['pinky_01_r']-B['index_01_r'])<0: Y=-Y
F=np.stack([X,Y,Z],1)                                               # canonical -> component
loc=lambda p:(np.asarray(p)-H)@F
AX={}
for d in G.DIG:
    for j in (1,2,3): AX[(d,j-1)]=cs(f'{d}_0{j}_r')
if __name__=='__main__' and len(sys.argv)<2:
    for d in G.DIG:
        for j in range(3):
            A=AX[(d,j)]; print(d,j+1,'x',(A[:,0]@F).round(2),'y',(A[:,1]@F).round(2),'z',(A[:,2]@F).round(2),'sim axis',(R.axis[d]@F).round(2))
        print('   heads',[loc(p).round(1).tolist() for p in R.head[d]])
def fk(d,Qs):
    h=R.head[d]; p=[h[0]]
    p.append(p[0]+Qs[0]@(h[1]-h[0])); p.append(p[1]+Qs[1]@(h[2]-h[1])); return p
def bones_from(QS):
    b={('hand',0):(H,np.eye(3),H),('fore',0):(H,np.eye(3),H)}
    for d in G.DIG:
        p=fk(d,QS[d]); 
        for j in range(3): b[(d,j)]=(R.head[d][j],QS[d][j],p[j])
    return b
def current(curl=1.0,thumb=(10,40,75),opp=20):
    QS={}
    anat=[86,104,78]
    for d in G.DIG:
        cum=0; q=[]
        for j in range(3):
            if d=='thumb': cum+=math.radians(thumb[j])*curl; q.append(rot(R.opp_axis,math.radians(opp)*curl)@rot(R.axis[d],cum))
            else: cum+=math.radians(anat[j])*curl-R.rest[d][j]; q.append(rot(R.axis[d],cum))
        QS[d]=q
    return QS
VIEWS={'thumbside':[8,-34,6],'front':[42,-4,4],'palm':[8,-6,36],'eye':[-26,-12,-22],'top':[6,2,-36]}
def show(QS,tag,views=VIEWS):
    from PIL import Image, ImageDraw
    pts=G.skin_pose(R,bones_from(QS)); P=(pts-H)@F; P=np.stack([P[:,0],P[:,1],-P[:,2]],1)   # draw with back of the hand up
    tr=R.tris; ims=[]
    for n in views:
        c=np.array(VIEWS[n],float); c[2]=-c[2]
        G.render({'h':(P,tr)},f'/tmp/fl_{n}.png',cam=c,look=[6,0,-1.5],lens=62,res=(480,400),handle=0.01)
        im=Image.open(f'/tmp/fl_{n}.png').convert('RGB'); ImageDraw.Draw(im).text((6,5),f'{tag}: {n}',fill=(255,255,120)); ims.append(im)
    W=Image.new('RGB',(480*len(ims),400)); [W.paste(i,(480*k,0)) for k,i in enumerate(ims)]; W.save(f'fist_{tag}.jpg',quality=88)
