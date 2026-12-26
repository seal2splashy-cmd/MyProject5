import sys
ARG=sys.argv[1] if len(sys.argv)>1 else ''; TAG=sys.argv[2] if len(sys.argv)>2 else 'n'
from fist_solve import *
import time
PALM=part(('hand',0))
def tipmask(d): return part((d,2))
def seg(d,j): return part((d,j))
# ---- fingers: one at a time, index -> little; closed to the palm, touching the neighbour, knuckle faces level
FQ={}; res={}
base={'index':(82,104,55),'middle':(88,106,70),'ring':(86,106,70),'pinky':(84,102,66)}
order=['middle','index','ring','pinky']; neigh={'middle':[],'index':['middle'],'ring':['middle'],'pinky':['ring']}
cur=L.current(.93); 
def evalf(d,v,full=False):
    QS=dict(cur); QS.update(FQ); QS[d]=finger(d,*v); P=skin(QS); N=normals(P)*SGN
    g=gap(P,N,tipmask(d),PALM); g2=gap(P,N,seg(d,1),PALM)
    p=[L.loc(q) for q in L.fk(d,QS[d])]
    c=0
    tipc=np.sort(g)[:12].mean()                      # the pad of the finger pressed 1 mm into the palm
    c+=6*(tipc+0.08)**2*10+12*np.sum(np.minimum(g+0.35,0)**2)+6*np.sum(np.minimum(g2+0.3,0)**2)
    for n in neigh[d]:
        if n in FQ:
            a=part((d,0),(d,1),(d,2)); b=part((n,0),(n,1),(n,2)); h=gap(P,N,a,b)
            c+=12*np.sum(np.minimum(h+0.12,0)**2)+15*(np.sort(h)[:25].mean()+0.05)**2
    c+=sum(w*(v[i]-base[d][i])**2 for i,w in enumerate((0.05,0.05,0.004)))+0.02*v[3]**2
    if d!='middle' and 'middle' in FQ:
        xm=L.loc(L.fk('middle',FQ['middle'])[1])[0]; want={'index':xm-0.35,'ring':xm-0.75,'pinky':xm-1.8}[d]; c+=0.25*(p[1][0]-want)**2
    return (c,tipc,g.min(),p) if full else c
FIX=json.loads(ARG) if ARG else {}
for d in order:
    if d in FIX:
        FQ[d]=finger(d,*FIX[d]); res[d]=FIX[d]; e=evalf(d,FIX[d],True); print(d,res[d],'(set) pad gap',round(e[1],2),'deepest',round(e[2],2),'joints',[q.round(1).tolist() for q in e[3]]); continue
    t=time.time(); bd=[(74,96),(92,118),(45,88),(-14,14)]
    r=differential_evolution(lambda v:evalf(d,v),bd,maxiter=14,popsize=7,seed=2,tol=1e-3,polish=False)
    r=minimize(lambda v:evalf(d,v),r.x,method='Nelder-Mead',options=dict(maxiter=80,xatol=.3,fatol=1e-3))
    FQ[d]=finger(d,*r.x); res[d]=r.x.round(1).tolist(); e=evalf(d,r.x,True); print(d,res[d],'cost',round(e[0],2),'pad gap',round(e[1],2),'deepest',round(e[2],2),'joints',[q.round(1).tolist() for q in e[3]],f'{time.time()-t:.0f}s',flush=True)
json.dump(res,open('fist_fingers.json','w'))

# ---- thumb: pad on the outside of the index and middle fingers' middle bones
QS0=dict(cur); QS0.update(FQ); 
fr=lambda d:[L.loc(q) for q in L.fk(d,QS0[d])]
I,M=fr('index'),fr('middle')
ti=(I[1]+I[2])/2; tm=(M[1]+M[2])/2      # middle bones, half way
print('index mid bone',ti.round(1),'middle mid bone',tm.round(1))
OUT=part(('index',0),('index',1),('index',2),('middle',0),('middle',1),('middle',2),('ring',1),('ring',2))
flexdir=lambda QS: unit(np.cross(QS['thumb'][2]@TH, QS['thumb'][2]@unit(R.head['thumb'][2]-R.head['thumb'][1])))
rest_pad=unit(np.cross(TH,unit(R.head['thumb'][2]-R.head['thumb'][1])))
padm=part(('thumb',2))&((N0@rest_pad)*SGN>0.45)
if (N0[part(('thumb',2))]@rest_pad*SGN).max()<.5: print('pad mask odd')
def evalt(v,full=False):
    QS=dict(QS0); QS['thumb']=thumb(*v); P=skin(QS); N=normals(P)*SGN
    gp=gap(P,N,padm,OUT); g2=gap(P,N,part(('thumb',2)),OUT); g1=gap(P,N,part(('thumb',1)),OUT); g0=gap(P,N,part(('thumb',0)),part(('index',1),('index',2)))
    J=[L.loc(q) for q in L.fk('thumb',QS['thumb'])]; dist=QS['thumb'][2]@(R.head['thumb'][2]-R.head['thumb'][1]); tip=J[2]+(dist@F)*0.95
    c=8*(np.sort(gp)[:40].mean()+0.06)**2*10+40*np.sum(np.minimum(g2+0.2,0)**2)+40*np.sum(np.minimum(g1+0.25,0)**2)+10*np.sum(np.minimum(g0+0.4,0)**2)
    want_ip=ti+np.array([-0.5,-1.7,1.5]); want_tip=tm+np.array([-0.1,-0.1,1.7])
    c+=0.8*np.sum((tip-want_tip)**2*np.array([1,1,.3]))+0.35*np.sum((J[2]-want_ip)**2*np.array([1,1,.3]))
    # outside the fist, always: thumb bones at least a finger and a thumb thick off the finger bones, on the palm side
    for q,lo in ((J[2],ti[2]+1.25),(tip,max(ti[2],tm[2])+1.35),((J[2]+tip)/2,ti[2]+1.45)): c+=25*max(0,lo-q[2])**2
    c+=25*max(0,max(J[2][0],tip[0])-(M[1][0]-0.2))**2          # and never in front of the knuckles you hit with
    c+=0.9*np.sum((J[1]-np.array([4.7,-3.9,4.5]))**2)                 # base joint beside the index finger, not hanging below it
    ga=gap(P,N,part(('thumb',1)),part(('index',1),('index',2))); c+=1.5*max(0,np.sort(ga)[:30].mean()-0.05)**2
    soft=np.array([15,25,10,30,35]); wid=np.array([25,25,25,30,35]); c+=0.05*np.sum(((np.array(v)-soft)/wid)**2)
    return (c,np.sort(gp)[:40].mean(),min(g2.min(),g1.min()),J,tip) if full else c
bd=[(-15,45),(-10,55),(-15,40),(0,60),(0,75)]; best=None
for s in range(3):
    r=differential_evolution(evalt,bd,maxiter=45,popsize=9,seed=s,polish=False); r=minimize(evalt,r.x,method='Nelder-Mead',options=dict(maxiter=200,xatol=.2,fatol=1e-3))
    if best is None or r.fun<best.fun: best=r
    print(s,round(r.fun,2),r.x.round(1),flush=True)
e=evalt(best.x,True); print('thumb',best.x.round(1),'pad gap',round(e[1],2),'deepest',round(e[2],2),'joints',[q.round(1).tolist() for q in e[3]],'tip',e[4].round(1))
res['thumb']=best.x.round(1).tolist(); json.dump(res,open('fist_solved.json','w'))
QS=dict(QS0); QS['thumb']=thumb(*best.x); L.show(QS,TAG)
