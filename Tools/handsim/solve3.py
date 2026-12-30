import sys; ARG=list(sys.argv); W=ARG[1]
import wrist, perbone, fit, grip3, grip_sim as G, numpy as np, json, os
from grip3 import *
from scipy.optimize import differential_evolution
from scipy.spatial import cKDTree
R_={'index':(1.18,.89,.85),'middle':(1.16,.81,.69),'ring':(1.13,.75,.61),'pinky':(.85,.69,.70)}
_old=perbone.march
def solve(P):
    P=dict(DEF,**P); g=G.GUN; fr=Frame(g['grip'],g['axis']); hf=Hull(superellipse(P['A'],P['B'],P['n'])); rigs=RG; sh={s:G.SHOULDER_CAM[s]-G.PIVOT_CAM for s in 'rl'}
    trig,th=fr.to2(np.array([.971,.002,-4.375])); trig=trig+np.array([P['trigger_inset'],0.])
    n=[0]
    def m(hull,p0,d0,lens,r,sign,mb,compress=.2,lo=-.35):
        d=min(R_,key=lambda k:abs(rigs['r'].len[k][0]-lens[0])); return _old(hull,p0,d0,lens,R_[d],sign,mb,compress,lo)
    grip3.march=m
    fire=dict(phi=P['fire_phi'],pad=P['fire_pad'],mcp_x=P['fire_mcp_x'],h=P['fire_h'],roll=P['fire_roll'],finger_r=1,compress=P['compress'],trigger=trig,trigger_h=th+P['trigger_dh'],trigger_cross=np.array([0.,-1.]),thumb_base=fr.to3(np.array(P['thumb_base'][:2]),P['thumb_base'][2]),thumb_aim=P['thumb_aim'],thumb_ip=P.get('thumb_ip_',P['thumb_ip']))
    br=solve_hand(rigs['r'],fr,hf,fire,sh['r'])
    hs=Hull(np.concatenate([hf.p,np.array(finger_points(rigs['r'],br,fr,P['hull_r'],which=('middle','ring','pinky'),hmax=2.5))]))
    sup=dict(phi=P['sup_phi'],pad=P['sup_pad'],mcp_x=P['sup_mcp_x'],h=P['sup_h'],roll=P['sup_roll'],finger_r=1,compress=P['compress'],thumb_base=fr.to3(np.array(P['sup_thumb_base'][:2]),P['sup_thumb_base'][2]),thumb_aim=P['sup_thumb_aim'],thumb_ip=P.get('sup_thumb_ip_',P['thumb_ip']),max_dev=P.get('sup_dev',28))
    bl=solve_hand(rigs['l'],fr,hs,sup,sh['l']); return dict(P=P,fr=fr,hf=hf,hs=hs,rigs=rigs,bones={'r':br,'l':bl})
RG={s:G.Rig(s) for s in 'rl'}
BASE=dict(compress=.12,hull_r=.8)
if os.path.exists('fire.json'): BASE.update(json.load(open('fire.json')))
if W!='sup' and os.path.exists('sup.json'): BASE.update(json.load(open('sup.json')))
def normals(P,t):
    n=np.zeros_like(P); f=np.cross(P[t[:,1]]-P[t[:,0]],P[t[:,2]]-P[t[:,0]])
    for k in range(3): np.add.at(n,t[:,k],f)
    return n/np.maximum(np.linalg.norm(n,axis=1),1e-9)[:,None]
SG={}
ARMS={k:wrist.Arm(RG[k]) for k in 'rl'}
def body(S,k):
    c=0; o=[]
    for w,P in wrist.HELD.items():
        _,Qh,Wp=S['bones'][k][('hand',0)]; p=np.array(wrist.POLE[w],float)*[1,-1 if k=='l' else 1,1]; b=ARMS[k].best(wrist.SH[k],Wp+P,Qh,G.unit(p)); t=np.degrees(b[1]); c+=.012*b[2][3]**2+2.5*max(0,b[2][4]-.75)+.0022*max(0,abs(t)-15)**2; o.append('%s f%.0f d%.0f r%.0f o%.1f e%.0f'%((w,)+tuple(b[2][:4])+(t,)))
    return c,o
def nrm(K,s,P):
    n=normals(P,RG[s].tris)
    if s not in SG: SG[s]=1. if (n*(P-P.mean(0))).sum()>0 else -1.
    return n*SG[s]
def cost_fire(P):
    S=solve(P); K=fit.skins(S); sec=fit.Sec(S['fr'],S['hf']); Q=K['r'].pose(S['bones']['r']); c=0; o={}
    for d in ('middle','ring','pinky'):
        for j in (0,1,2):
            g,h=sec.sd(Q[K['r'].pads[(d,j)]]); v=np.sort(g)[:max(4,len(g)//8)].mean(); o[d+str(j)]=v; c+=(3 if j==2 else 1)*max(0,abs(v)-.04)**2*40+20*max(0,-.12-g.min())**2
    g,h=sec.sd(Q[K['r'].palm]); m=(h>-6)&(h<2.2); o['palm']=np.percentile(g[m],25); o['palmin']=g[m].min(); c+=30*max(0,o['palm']-.05)**2+3*max(0,-.55-o['palmin'])**2
    b,o['body']=body(S,'r'); c+=b
    return c,o,S
def cost_sup(P,full=False):
    S=solve(P); K=fit.skins(S); sec=fit.Sec(S['fr'],S['hf']); QR=K['r'].pose(S['bones']['r']); QL=K['l'].pose(S['bones']['l']); nR=nrm(K,'r',QR); t=cKDTree(QR)
    hand=np.array([k[0]!='fore' for k in K['l'].keys])[K['l'].dom]
    e,i=t.query(QL); s=np.einsum('ij,ij->i',QL-QR[i],nR[i]); sd=np.where(s<0,-e,e); sd=np.where(e>1.8,e,sd); g,h=sec.sd(QL); g=np.where((h>-6)&(h<2.2),g,9.); a=np.minimum(sd,g); o={}; c=0
    for d in ('index','middle','ring','pinky'):
        for j in (0,1,2):
            v=np.sort(a[K['l'].pads[(d,j)]]); v=v[:max(4,len(v)//8)].mean(); o['l_%s%d'%(d,j)]=v; c+=(2 if j==2 else 1)*6*max(0,abs(v)-.08)**2
    p=a[K['l'].palm]; o['palm20']=np.percentile(p,20); o['palm50']=np.percentile(p,50); o['touch']=(p<.25).mean(); c+=14*max(0,o['palm20'])**2+8*max(0,o['palm50']-.2)**2
    gp=g[K['l'].palm]; o['heel_on_grip']=np.sort(gp)[:25].mean(); c+=10*max(0,abs(o['heel_on_grip'])-.05)**2
    dp=np.minimum(a[hand]+.18,0); o['deep']=a[hand].min(); o['inside']=(a[hand]<-.25).mean(); c+=.05*np.sum(dp**2)
    # wrists apart, forearm not bent past what a wrist can do
    Qh=S['bones']['l'][('hand',0)][1]; Qf=S['bones']['l'][('fore',0)][1]; w=np.degrees(np.arccos(np.clip((np.trace(Qh@Qf.T)-1)/2,-1,1))); b,bo=body(S,'l'); c+=b; o['c']=c; o['b']=b; S['body']=bo
    return (c,o,S) if full else c
if W=='fire':
    N=['fire_phi','fire_pad','fire_mcp_x','fire_h','fire_roll','compress']; B=[(78,116),(1.5,2.7),(-1.2,1.6),(1.25,2.0),(4,31),(.05,.3)]
    f=lambda v:cost_fire(dict(BASE,**dict(zip(N,v))))[0]
    print('now',[round(x,2) if not isinstance(x,dict) else {k:(round(float(y),2) if k!='body' else y) for k,y in x.items()} for x in cost_fire(BASE)[:2]])
    r=differential_evolution(f,B,maxiter=22,popsize=7,seed=1,polish=False); v=dict(zip(N,map(float,r.x))); json.dump(v,open('fire.json','w')); c,o,S=cost_fire(dict(BASE,**v)); print(c,v,{k:(round(float(y),2) if k!='body' else y) for k,y in o.items()})
if W=='sup':
    N=['sup_phi','sup_pad','sup_mcp_x','sup_h','sup_roll','hull_r','sup_dev','tx','ty','tz','ax','az']; B=[(-130,-48),(.2,2.6),(-.5,4.0),(-2.8,1.8),(-28,38),(.35,.9),(10,32),(-1.5,2.5),(-4.,-1.8),(1.,3.4),(-.5,.1),(-.35,.2)]
    def un(v): d=dict(zip(N,map(float,v))); d['sup_thumb_base']=(d.pop('tx'),d.pop('ty'),d.pop('tz')); d['sup_thumb_aim']=(.97,-d.pop('ax'),d.pop('az')); return d
    def f(v):
        try: return cost_sup(dict(BASE,**un(v)))
        except AssertionError: return 1e3
    print('now',{k:round(float(y),2) for k,y in cost_sup(BASE,True)[1].items()},flush=True)
    r=differential_evolution(f,B,maxiter=int(ARG[2]),popsize=6,seed=2,polish=False,workers=1); v=un(r.x); json.dump(v,open('sup.json','w')); c,o,S=cost_sup(dict(BASE,**v),True); print(S['body'],v,{k:round(float(y),2) for k,y in o.items()})
if W=='pic':
    c,o,S=cost_sup(BASE,True); fit.show(S,ARG[2])

def frame_sd(P):
    """the slab of the frame and slide above the grip"""
    q=np.stack([np.maximum(-6.5-P[:,0],P[:,0]-16.),np.abs(P[:,1])-1.42,np.maximum(-3.3-P[:,2],P[:,2]-3.)],1); return np.where((q>0).any(1),np.linalg.norm(np.maximum(q,0),axis=1),q.max(1))
def ang(R): return np.degrees(np.arccos(np.clip((np.trace(R)-1)/2,-1,1)))
if W in('thumbl','thumbr'):
    sd='l' if W=='thumbl' else 'r'; pre='sup_' if sd=='l' else ''; S0=solve(BASE); K=fit.skins(S0); sec=fit.Sec(S0['fr'],S0['hf']); O='r' if sd=='l' else 'l'
    QO=K[O].pose(S0['bones'][O]); nO=nrm(K,O,QO); tO=cKDTree(QO); keys=K[sd].keys; dom=np.array([k[0]=='thumb' for k in keys])[K[sd].dom]; tipm=K[sd].pads[('thumb',2)]; own=~dom&np.array([k[0] not in('fore','index') for k in keys])[K[sd].dom]
    def ev(v,full=False):
        P=dict(BASE); P[pre+'thumb_base']=tuple(map(float,v[:3])); P[pre+'thumb_aim']=(.97,float(v[3]),float(v[4])); P['thumb_ip']=float(v[5]); P[pre+'thumb_ip_']=float(v[5]); S=solve(P); B_=S['bones'][sd]; Q=K[sd].pose(B_)
        Qh=B_[('hand',0)][1]; r=[B_[('thumb',j)][1] for j in range(3)]; a0=ang(Qh.T@r[0]); a1=ang(r[0].T@r[1]); T=Q[dom]
        e,i=tO.query(T); s=np.einsum('ij,ij->i',T-QO[i],nO[i]); so=np.where(s<0,-e,e); so=np.where(e>1.8,e,so) if sd=='l' else np.full(len(T),9.)
        g,h=sec.sd(T); g=np.where((h>-6)&(h<2.2),g,9.); f=frame_sd(T); a=np.minimum(np.minimum(g,f),so)
        idx=np.zeros(len(Q),bool); idx[tipm]=1; t=np.sort(a[idx[dom]])[:12].mean(); tip=B_[('thumb',2)][2]+r[2]@(RG[sd].head['thumb'][2]-RG[sd].head['thumb'][1])*.8
        o=dict(root=a0,mcp=a1,pad=t,deep=a.min(),tip=[round(float(x),1) for x in tip]); c=.02*max(0,a0-26)**2+.02*max(0,a1-32)**2+30*max(0,abs(t)-.05)**2+.4*np.sum(np.minimum(a+.12,0)**2)
        want=np.array([4.2,-2.5,-1.7]) if sd=='l' else np.array([1.4,-2.3,-1.1]); c+=.30*np.sum((tip-want)**2); o['c']=c
        return (c,o,S,P) if full else c
    N0=list(BASE.get(pre+'thumb_base',DEF[pre+'thumb_base']))+list(BASE.get(pre+'thumb_aim',DEF[pre+'thumb_aim'])[1:])+[12]
    print('now',ev(N0,True)[1]); r=differential_evolution(ev,([(-3,3),(-4.6,-2.2),(2.5,5.4),(-.15,.45),(.02,.55),(-12,6)]),maxiter=30,popsize=7,seed=3,polish=False); c,o,S,P=ev(r.x,True); print(o,{k:P[k] for k in(pre+'thumb_base',pre+'thumb_aim','thumb_ip')})
    F='sup.json' if sd=='l' else 'fire.json'; j=json.load(open(F)); j[pre+'thumb_base']=P[pre+'thumb_base']; j[pre+'thumb_aim']=P[pre+'thumb_aim']; j[pre+'thumb_ip_']=P['thumb_ip']; json.dump(j,open(F,'w'))
if W=='wrist':
    import wrist; c,o,S=cost_sup(BASE,True); A_={k:wrist.Arm(RG[k]) for k in 'rl'}; wrist.look(RG,S['bones'],A_,True)
