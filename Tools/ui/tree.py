import sys; sys.path.insert(0,'/home/claude/ui')
from flesh import *
import json
W,Hh=16.,9.; h,w=720,1280; X,Y=np.meshgrid(np.linspace(-8,8,w),np.linspace(4.5,-4.5,h))
f=lambda s,o,sd: fbm(h,w,s,o,.5,sd)
warp=.35*f(160,3,1)
H=.20*f(230,3,2)+.018*f(60,3,3); veins=ridges(h,w,170,4,9)*.8+ridges(h,w,90,5,12)*.4
H+=.05*veins; n=f(120,5,6)
col=np.stack([.13+.035*n,.028+.012*n,.026+.01*n],-1); col=col*(1-.55*veins[...,None])+np.array([.10,.012,.03])*.55*veins[...,None]
rough=np.full(H.shape,.58)+.05*f(60,3,8); wet=np.full(H.shape,.05); glow=np.zeros((h,w,3))
root=np.array([0,-3.1])
B={'ecto':[root,(-2.2,-2.2),(-4.2,-1.0),(-5.0,.7),(-5.2,2.6)],'meso':[root,(.1,-1.6),(-.12,0.0),(.1,1.5),(0,3.0)],'endo':[root,(2.2,-2.2),(4.2,-1.0),(5.0,.7),(5.2,2.6)]}
nodes={'ecto':[(-3.55,-1.45),(-4.75,-.1),(-5.1,1.35),(-5.2,2.75)],'meso':[(.05,-1.55),(-.1,-.1),(.08,1.35),(0,2.75)],'endo':[(3.55,-1.45),(4.75,-.1),(5.1,1.35),(5.2,2.75)]}
def smax(a,b,k=.12): m=np.clip(.5+.5*(a-b)/k,0,1); return a*m+b*(1-m)+k*m*(1-m)
def lay(d,r,prof,c,rg):
    global H,col,rough,wet
    t=np.clip(1-(d/r)**2,0,1); hh=prof*np.sqrt(t)+.03; a=np.clip((r-d)/(.16*r),0,1); H=np.where(d<r*1.02,smax(H,hh),H); col[:]=col*(1-a[...,None])+c*a[...,None]; rough[:]=rough*(1-a)+rg*a; wet[:]=wet*(1-a)+.5*a
    s=np.exp(-np.maximum(d-r,0)/.16)*(d>r); col[:]*=(1-.6*s)[...,None]
for name,P in B.items():
    pts=catmull(P); d,off,s=tube(X,Y,pts); side=[]
    r=.46*(1-.42*s)
    if name=='ecto':   # nerve: pale myelin beads, fine side fibres
        r=.30*(1-.35*s)*(1+.16*np.abs(np.sin(s*46))); c=np.array([.62,.50,.33])*(.85+.14*f(30,3,11))[...,None]; c=np.where((np.abs(np.sin(s*46))<.16)[...,None],c*np.array([.55,.32,.3]),c); prof=.34; rg=.3
        for k in range(26):
            i=RNG.randint(60,len(pts)-1); a=RNG.uniform(0,6.28); L=RNG.uniform(.6,1.5); q=[pts[i]]; 
            for _ in range(5): a+=RNG.normal(0,.5); q.append(q[-1]+L/5*np.array([math.cos(a),math.sin(a)]))
            side.append((np.array(q),.035,np.array([.55,.42,.27])))
    elif name=='meso': # muscle: long fibres, tendon at the ends
        fib=np.sin(off/r*13+1.6*f(140,2,12)); r=r*1.12; c=np.stack([.40+.10*fib,.035+.02*fib,.03+.015*fib],-1); te=np.clip((s-.86)/.12,0,1)[...,None]; c=c*(1-te)+np.array([.62,.52,.42])*te; prof=.46*(1+.10*fib); rg=.26
    else:              # gut: folded, bulging, with small vessels
        bul=np.abs(np.sin(s*58+.8*f(120,2,13))); r=r*1.08*(1+.14*bul); c=np.array([.50,.20,.16])*(.78+.3*bul)[...,None]; vv=ridges(h,w,60,14,14)[...,None]; c=c*(1-.6*vv)+np.array([.25,.02,.05])*.6*vv; prof=.44*(1+.12*bul); rg=.2
    for q,rr,cc in side: dd,_,ss=tube(X,Y,catmull(q,120)); lay(dd,rr*(1.2-ss),.09,np.broadcast_to(cc,col.shape),.35)
    lay(d,r,prof,np.array(c),rg)
# the embryo they all grow from
d=np.hypot((X-root[0])/1.15,(Y-root[1])); lay(d,.78*np.ones_like(d),.62,np.stack([.46+.05*f(40,3,20),.13+.03*f(40,3,21),.10*np.ones_like(d)],-1),.16)
owned={'ecto':1,'meso':2,'endo':1}; tint={'ecto':(1.0,.72,.28),'meso':(1.0,.10,.05),'endo':(.95,.42,.30)}
for name,L in nodes.items():
    for i,(x,y) in enumerate(L):
        wob=1+.05*np.sin(5*np.arctan2(Y-y,X-x)+i)+.03*np.sin(9*np.arctan2(Y-y,X-x)+2*i); d=np.hypot(X-x,Y-y)/wob; st=0 if i<owned[name] else (1 if i==owned[name] else 2)
        lip=np.exp(-((d-.52)/.10)**2); H=H+.26*lip*(d<.9); a=np.clip((.62-d)/.08,0,1)[...,None]
        flesh=np.array([.36,.05,.045]) if st<2 else np.array([.085,.05,.045]); col[:]=col*(1-a)+flesh*(.8+.2*f(24,3,40+i))[...,None]*a
        eye=d<.44; dome=.62*np.sqrt(np.clip(1-(d/.46)**2,0,1))+.2
        if st<2: H=np.where(eye,np.maximum(H,dome*(1 if st==0 else .72)),H)
        else:
            k=np.clip((.56-d)/.06,0,1); H=H*(1-k)+(.34-.10*(1-(np.minimum(d,.5)/.5)**2)+.035*f(26,3,60+i))*k
        t=np.array(tint[name]); e=np.clip((.45-d)/.05,0,1)[...,None]
        if st==0: col[:]=col*(1-e)+t*.45*e; glow+=e*t*(.55*np.exp(-(d/.30)**2)+.10)[...,None]; rough[eye]=.07; wet[eye]=.9; glow+=np.exp(-((d-.6)/.35)**2)[...,None]*t*.03
        elif st==1: col[:]=col*(1-e)+(t*.22+.10)*e; glow+=e*t*(.09*np.exp(-(d/.22)**2))[...,None]; rough[eye]=.12; wet[eye]=.7
        else: rough[d<.62]=.7; wet[d<.62]=.02
vig=np.clip(1.12-.045*(X**2*.6+Y**2*1.5),.12,1)[...,None]; col*=vig
render('/home/claude/ui/tree.png',gaussian_filter(H,.6),col,None,W,Hh,(1920,1080),int(sys.argv[1]) if len(sys.argv)>1 else 40,glow,np.clip(rough,.05,.9),1.0,wet)
json.dump(dict(nodes=nodes,owned=owned),open('/home/claude/ui/tree.json','w'))
