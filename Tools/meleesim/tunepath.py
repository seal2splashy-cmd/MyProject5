import sys; WHICH=sys.argv[1:] or ['TWO.A','TWO.B','ONE.A','ONE.B','ONE.C']; sys.argv=['x','pipe','1']
exec(open('motion.py').read().split("if __name__=='__main__':\n    if 'old'")[0].replace('ARGV=sys.argv[1:]; ',''))
import time
J=json.load(open('tuned.json')); ORIG=dict(TWO=dict(TWO),ONE=dict(ONE)); load()
def un(K,x):
    R=rot((0,0,1),x[3]/57.3)@rot(U(np.cross(K.R[:,0],[0,0,1])),x[4]/57.3)@K.R; R=rot(R[:,0],x[5]/57.3)@R
    k=Key.__new__(Key); k.h=K.h+x[:3]; k.R=R; return k
def run(setn,ks,rest,full=False):
    S_={'Z':ks}; seq=[(ks[0].h,ks[0].R)]
    for s in np.linspace(.12,1,11): seq.append(path(S_,'Z',s,None))
    for t in (.35,.7,1.):   # back to rest
        seq.append((ks[2].h*(1-t)+rest.h*t,slerp(ks[2].R,rest.R,t)))
    tot=0; worst=0; info=[]
    for m,sc,sl in USE[setn]:
        for s,off in ((1,0),(-1,m-(sc or 0))):
            if s<0 and sc is None: continue
            p,q=D(0),D(0); prev=None
            for i,(h,R) in enumerate(seq):
                g=h-R[:,0]*off; o=(D*18)(); lean=0 if i in(0,14) else 5
                k=Lb.best(s,A(g),A(R[:,0]),A(R[:,2]),D(lean),D(sl),C.byref(p),C.byref(q),1 if i==0 else 0,o)
                a=abs(o[0]); lim=max(0,a-84)/6+max(0,o[1]-60)/8+max(0,-o[1]-56)/8+max(0,o[2]-20)/6+max(0,-o[2]-36)/6+max(0,o[4]+1)
                jump=0 if prev is None else ((abs(p.value-prev[0])+.6*abs(q.value-prev[1]))*57.3/30)**2
                prev=(p.value,q.value); tot+=k+lim*lim*2+.25*jump; worst=max(worst,k+lim*3)
                if full: info.append((m,s,i,round(o[0]),round(o[1]),round(o[2]),round(o[4],1),round(p.value*57.3),round(q.value*57.3)))
    n=len(seq)*sum(1 if u[1] is None else 2 for u in USE[setn]); c=tot/n+.35*worst
    return (c,info) if full else c
def tunepath(setn,key):
    O=ORIG[setn][key]; rest=(TWO if setn=='TWO' else ONE)['rest']; S_=(TWO if setn=='TWO' else ONE); W0=S_[key][0]; best_=None
    wh=np.array([8,8,8.]); 
    def ks(x): return (W0,un(O[1],x[:6]),un(O[2],x[6:]))
    def f(x):
        k=ks(x); c=run(setn,k,rest)
        c+=.25*(np.sum((x[:3]/6)**2)+(x[3]/14)**2+(x[4]/14)**2+(x[5]/25)**2)+.12*(np.sum((x[6:9]/9)**2)+(x[9]/28)**2+(x[10]/25)**2+(x[11]/80)**2)
        # the blow has to pass through the middle of the view: line from hands to head near the crosshair at the hit
        h=k[1]; tip=h.h+h.R[:,0]*45; c+=.3*((tip[1]/tip[0]*57.3)/8)**2+.3*(max(0,abs(tip[2]/tip[0]*57.3-4)-8)/6)**2
        return c+(max(0,k[2].h[0]-56)/2)**2+(max(0,-36-k[2].h[2])/2)**2
    for sd,roll in enumerate((0,-60,60,120,-120)):
        x0=np.zeros(12); x0[11]=roll; x0[0]=3; x0[2]=-3
        sim=np.vstack([x0]+[x0+np.eye(12)[k]*([4,4,4,10,10,15]*2)[k] for k in range(12)])
        r=minimize(f,x0,method='Nelder-Mead',options=dict(maxiter=900,xatol=.2,fatol=2e-3,initial_simplex=sim,adaptive=True))
        r=minimize(f,r.x,method='Nelder-Mead',options=dict(maxiter=500,xatol=.2,fatol=2e-3,adaptive=True))
        if best_ is None or r.fun<best_.fun: best_=r
        print('  ',setn,key,'start roll',roll,'->',round(r.fun,2),flush=True)
    return ks(best_.x),run(setn,ks(best_.x),rest,True)
if __name__=='__main__':
    out={}
    for w_ in WHICH:
        t=time.time(); setn,key=w_.split('.'); k,(c,info)=tunepath(setn,key)
        for i in (1,2): out[f'{w_}{i}']=(k[i].h.round(1).tolist(),k[i].R[:,0].round(3).tolist(),k[i].R[:,2].round(3).tolist()); print(w_,i,out[f'{w_}{i}'])
        X=np.array([q[3:7] for q in info]); print('   roll %d..%d flex %d..%d dev %d..%d reach %.1f  (%.0fs)'%(X[:,0].min(),X[:,0].max(),X[:,1].min(),X[:,1].max(),X[:,2].min(),X[:,2].max(),X[:,3].max(),time.time()-t),flush=True)
        json.dump(out,open('path_'+w_+'.json','w'))
