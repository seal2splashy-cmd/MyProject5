import sys; sys.argv=['x','pipe','1']
src=open('swing.py').read(); exec(src[:src.find('if __name__')])
import ctypes as C
from scipy.optimize import minimize
Lb=C.CDLL('./libergo.so'); D=C.c_double; Lb.best.restype=D; A=lambda v:(D*len(v))(*[float(x) for x in v])
def hands(h,R,main,sec,slip,lean,full=False):
    tot=0; o_=[]
    for s,off in ((1,0),(-1,main-(sec or 0))):
        if s<0 and sec is None: continue
        g=h-R[:,0]*off; ph,th=D(0),D(0); o=(D*18)(); k=Lb.best(s,A(g),A(R[:,0]),A(R[:,2]),D(lean),D(slip),C.byref(ph),C.byref(th),1,o); tot+=k; o_.append((k,ph.value*57.3,th.value*57.3,list(o)))
    return o_ if full else tot
USE={'TWO':[(25,12.5,80),(33,12,40)],'ONE':[(7,None,40)]}
WT={0:(5,10,25),1:(7,12,14),2:(8,22,60)}; LEAN={0:0,1:7,2:6}
def tune(setn,K,i):
    wh,wb,we=WT[i]; lean=LEAN[i]
    def un(x):
        R=rot((0,0,1),x[3]/57.3)@rot(U(np.cross(K.R[:,0],[0,0,1])),x[4]/57.3)@K.R; R=rot(R[:,0],x[5]/57.3)@R; return K.h+x[:3],R
    def f(x):
        h,R=un(x); c=sum(hands(h,R,m,s,sl,lean) for m,s,sl in USE[setn])/len(USE[setn])
        return c+.5*np.sum((x[:3]/wh)**2)+.5*((x[3]/wb)**2+(x[4]/wb)**2)+.5*(x[5]/we)**2+(max(0,h[2]-10)/3)**2
    b=None
    for sd in range(4):
        x0=np.random.RandomState(sd).normal(0,1,6)*np.array([wh]*3+[wb]*2+[we])*(.5 if sd else 0)
        r=minimize(f,x0,method='Nelder-Mead',options=dict(maxiter=500,xatol=.1,fatol=1e-3,initial_simplex=np.vstack([x0]+[x0+np.eye(6)[k]*[4,4,4,8,8,12][k] for k in range(6)])))
        if b is None or r.fun<b.fun: b=r
    return un(b.x),b
if __name__=='__main__':
    out={}
    for setn,S_ in (('TWO',TWO),('ONE',ONE)):
        for key in ('rest','A','B','C'):
            ks=[S_[key]] if isinstance(S_[key],Key) else S_[key]
            for i,K in enumerate(ks):
                ii=i if len(ks)>1 else 0; c0=[round(hands(K.h,K.R,m,s,sl,LEAN[ii]),1) for m,s,sl in USE[setn]]
                (h,R),b=tune(setn,K,ii); c1=[round(hands(h,R,m,s,sl,LEAN[ii]),1) for m,s,sl in USE[setn]]
                out[f'{setn}.{key}{i}']=(h.round(1).tolist(),R[:,0].round(3).tolist(),R[:,2].round(3).tolist())
                print(f'{setn} {key}{i}: cost {c0} -> {c1}  hand {K.h} -> {h.round(1)}  blade {K.R[:,0].round(2)} -> {R[:,0].round(2)}  edge {K.R[:,2].round(2)} -> {R[:,2].round(2)}',flush=True)
                for m,s,sl in USE[setn]:
                    print('      ',' | '.join('%s roll %4.0f flex %4.0f dev %4.0f reach %5.1f elbow-up %.1f turn %4.0f'%('RL'[n],*o[3][:3],o[3][4],o[3][3],o[1]) for n,o in enumerate(hands(h,R,m,s,sl,LEAN[ii],True))))
    json.dump(out,open('tuned.json','w'))
