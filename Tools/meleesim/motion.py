import sys; ARGV=sys.argv[1:]; sys.argv=['x','pipe','1']
exec(open('tune.py').read().split("if __name__=='__main__':")[0])
def load(f='tuned.json'):
    J=json.load(open(f)); 
    for n,S_ in (('TWO',TWO),('ONE',ONE)):
        for k in ('A','B','C'): S_[k]=tuple(Key(*J[f'{n}.{k}{i}']) for i in range(3))
        S_['rest']=Key(*J[f'{n}.rest0'])
SL={'pipe':80,'crowbar':70,'axe':40,'machete':40}
def track(wn,fr,dt):
    """live tracking: each tick start from last tick's answer, limited turning speed - as the game will do it"""
    w=W[wn]; st={}; rows=[]
    for t,ph,H,R,a in fr:
        row=[t,ph]
        for s,off in ((1,0),(-1,w['main']-(w['sec'] or 0))):
            if s<0 and w['sec'] is None: continue
            g=H-R[:,0]*off; lean=0.
            if s not in st: p,q=D(0),D(0); Lb.best(s,A(g),A(R[:,0]),A(R[:,2]),D(lean),D(SL[wn]),C.byref(p),C.byref(q),1,None); st[s]=[p.value,q.value]
            p,q=D(st[s][0]),D(st[s][1]); o=(D*18)(); Lb.best(s,A(g),A(R[:,0]),A(R[:,2]),D(lean),D(SL[wn]),C.byref(p),C.byref(q),0,o)
            k=1-math.exp(-18*dt); st[s]=[st[s][0]+(p.value-st[s][0])*k,st[s][1]+(q.value-st[s][1])*k]
            Lb.conf(s,A(g),A(R[:,0]),A(R[:,2]),D(lean),D(st[s][0]),D(st[s][1]),D(SL[wn]),o); row+=[st[s][0]*57.3,st[s][1]*57.3]+list(o)[:5]
        rows.append(row)
    return rows
Lb.conf.restype=D
if __name__=='__main__':
    if 'old' not in ARGV: load('swings.json')
    for wn in ('pipe','crowbar','axe','machete'):
        for nm,seq in (('forehand+backhand',[('A',0),('B',0)]),('overhead',[('C',.25)])):
            fr,peak,log=simulate(wn,seq,dt=1/120,sub=4); r=track(wn,fr,1/120); n=(len(r[0])-2)//7
            out=[]
            for h in range(n):
                b=2+7*h; X=np.array([[q[b+k] for k in range(7)] for q in r]); lim=(np.abs(X[:,2])>88)|(X[:,3]>75)|(X[:,3]<-70)|(X[:,4]>30)|(X[:,4]<-48)
                w_=np.abs(np.diff(X[:,:2],axis=0)).max(0)*120
                out.append('%s roll %.0f..%.0f flex %.0f..%.0f dev %.0f..%.0f reach %.0f over limit %d/%d frames, turns %.0f deg/s'%('RL'[h],X[:,2].min(),X[:,2].max(),X[:,3].min(),X[:,3].max(),X[:,4].min(),X[:,4].max(),X[:,6].max(),lim.sum(),len(r),w_[0]))
                if lim.any() and 'v' in ARGV: print('      ',[ (round(r[i][0],2),r[i][1],[round(z) for z in X[i,2:5]]) for i in np.nonzero(lim)[0][::3]])
            print(wn,nm,'peak %.0f'%peak); [print('   ',o) for o in out]
