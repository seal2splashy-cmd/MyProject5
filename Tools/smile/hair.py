import time; T0=time.time(); print('hair starts',flush=True)
# strands, laid over the shape she came with
SEG=18; PX=.010; O=Vector((0,-.022,1.612)); LB,RB=LC['l'],LC['r']
hf=[f for f,k,_ in F_ if k==IX['hair_under']]; tri=[(V[f[1]]-V[f[0]]).cross(V[f[2]]-V[f[0]]) for f in hf]; ok=[i for i,f in enumerate(hf) if tri[i].length>1e-9 and sum(DK.get(k,1) for k in f)>=2]; hf=[hf[i] for i in ok]; tri=[tri[i] for i in ok]; ar_=[t.length for t in tri]
outn=lambda p,n:n if n.dot(p-Vector((O.x,O.y,min(O.z,p.z+.01))))>0 else -n
def onhead(q): h=HT.find_nearest(q); return h[0],outn(h[0],h[1])
def clear(q,off):
    if q.z>1.49: c,n=onhead(q); e=(q-c).dot(n); q=q+n*(off-e) if e<off and (q-c).length<.05 else q
    if q.z<1.50:
        h=SUIT.find_nearest(q,.08)
        if h[0]: n=h[1]; n=n if n.dot(h[0]-Vector((h[0].x*.6,-.01,h[0].z-.03)))>0 else -n; e=(q-h[0]).dot(n); q=q+n*(off+.003-e) if e<off+.003 else q
    return q
def even(P,m=SEG):
    for _ in range(2): P=[P[0]]+[(a+b*2+c)/4 for a,b,c in zip(P,P[1:],P[2:])]+[P[-1]]
    L=[0.]
    for a,b in zip(P,P[1:]): L.append(L[-1]+(b-a).length)
    Q,j=[],0
    for i in range(m+1):
        t=L[-1]*i/m
        while j<len(L)-2 and L[j+1]<t: j+=1
        Q.append(P[j].lerp(P[j+1],clamp((t-L[j])/max(L[j+1]-L[j],1e-6))))
    return Q
def walk(p,n,T,off,bias,stop=.010,most=.34):
    """over her head to T, staying on the surface"""
    P=[p-n*.0015]; q=p+n*.0008; d=bias-n*bias.dot(n); d=d.normalized() if d.length>1e-6 else (T-q).normalized(); L=0
    for _i in range(48):
        if L>=most: break
        u=T-q
        if u.length<stop: break
        c,m=onhead(q); near_=smooth(.012,.05,u.length); t=u.normalized(); t=t-m*t.dot(m)*near_; d=d*.62+t*.42; d=(d-m*d.dot(m)*near_).normalized(); o=q; q=q+d*.0085; c,m=onhead(q); e=(q-c).dot(m); q=q+m*(off*smooth(0,.03,L)+.0006-e)*(1. if e<off or near_>.5 else 0.); L+=(q-o).length; P.append(q)
    return P
# the bones of it: a lock in front of each shoulder, and the ponytail
_d=Vector((-.34,.66,.67)).normalized(); _c=HT.ray_cast(O+_d*.3,-_d); _c,_n=_c[0],outn(_c[0],_c[1]); TIE=_c+_n*.0085; print('tie',TIE); PONY=[TIE,TIE+Vector((-.008,.020,.017)),TIE+Vector((-.018,.038,.012)),TIE+Vector((-.026,.050,-.014)),TIE+Vector((-.031,.054,-.060)),TIE+Vector((-.034,.054,-.115)),TIE+Vector((-.040,.055,-.175)),TIE+Vector((-.048,.058,-.235)),TIE+Vector((-.054,.062,-.295)),TIE+Vector((-.056,.064,-.355)),TIE+Vector((-.054,.062,-.410))]; PR=[.006,.010,.017,.022,.025,.026,.027,.028,.026,.021,.012]
def along(P,t): f=clamp(t)*(len(P)-1); i=min(int(f),len(P)-2); return P[i].lerp(P[i+1],f-i)
def alongf(P,t): f=clamp(t)*(len(P)-1); i=min(int(f),len(P)-2); return P[i]+(P[i+1]-P[i])*(f-i)
def ext(P,d): L=even(P,24); return L+[L[-1]+(L[-1]-L[-3]).normalized()*d*k/5+Vector((0,.012*k/5,0)) for k in range(1,6)]
def startlock(P,sg):
    P=P[3:]; q=P[0]; q=Vector((sg*max(abs(q.x),.066),q.y,q.z)); P[0]=q; t=clear(Vector((sg*.074,q.y+.010,1.612)),.007); print('lock starts',t,q); return [t]+P
CL={'l':ext(startlock(LB,1),.075),'r':ext(startlock(RB,-1),.050)}
for n_,P,nb in(('hair_00',CL['l'],7),('hair_01',CL['r'],7),('hair_02',PONY[1:],8)):
    P=even(P,nb)
    for i in range(nb): BONES['%s_%02d'%(n_,i+1)]=P[i]; PAR['%s_%02d'%(n_,i+1)]='%s_%02d'%(n_,i) if i else 'head'
def hw(n_,nb,ts,t0=.0):
    W_=[]
    for t in ts:
        if t<=0: W_.append({'head':1.}); continue
        f=clamp(t)*nb; j=min(int(f),nb-1); u=f-j; hang=smooth(0,.12,t); d=collections.defaultdict(float); d['head']+=1-hang; d['%s_%02d'%(n_,j+1)]+=hang*(1-.5*u if j<nb-1 else 1)
        if j<nb-1: d['%s_%02d'%(n_,j+2)]+=hang*u*.5
        W_.append(dict(d))
    return W_
def ribbon(P,W_,wd,sh,q_,tip=.8,rt=.05):
    rows=[]; m=len(P)-1
    for i,c in enumerate(P):
        d=(P[min(i+1,m)]-P[max(i-1,0)]).normalized(); o=(c-O) if c.z>1.56 else Vector((c.x,c.y+.01,0)); s_=d.cross(o); s_=s_.normalized() if s_.length>1e-7 else d.orthogonal().normalized(); up=s_.cross(d).normalized(); t=i/m; w=wd*(rt+(1-rt)*smooth(0,.25,t))*(1-tip*smooth(.72,1.,t)); rows.append([vert(c+s_*w*x+up*(.0010*(1-x*x)),(clamp(sh*.7+.3*(x*.5+.5)),t,0,1),W_[i]) for x in(-1,0,1)])
    for i,(a,b) in enumerate(zip(rows,rows[1:])):
        for j in range(2): face((a[j],b[j],b[j+1],a[j+1]),'hair',[(j/2+q_*.37,i/m),(j/2+q_*.37,(i+1)/m),((j+1)/2+q_*.37,(i+1)/m),((j+1)/2+q_*.37,i/m)])
def thread(P,W_,r,sh):
    m=len(P)-1; pr=None
    for i,c in enumerate(P):
        d=(P[min(i+1,m)]-P[max(i-1,0)]).normalized(); o=(c-O) if c.z>1.56 else Vector((c.x,c.y+.01,0)); s_=d.cross(o); s_=s_.normalized() if s_.length>1e-7 else d.orthogonal().normalized(); w=r*1.35*(1-.75*(i/m)**2); q=(vert(c-s_*w,(sh,i/m,0,1),W_[i]),vert(c+s_*w,(sh,i/m,0,1),W_[i]))
        if pr: face((pr[0],q[0],q[1],pr[1]),'hair',[(sh*9,(i-1)/m),(sh*9,i/m),(sh*9+.1,i/m),(sh*9+.1,(i-1)/m)])
        pr=q
def root():
    i=rnd.choices(range(len(hf)),ar_)[0]; f=hf[i]; a,b=sorted((rnd.random(),rnd.random())); p=V[f[0]]*a+V[f[1]]*(b-a)+V[f[2]]*(1-b); return p,outn(p,tri[i].normalized())
YB=-.052
def strand(off,part_=None):
    for _t in range(12):
        r=strand1(off,part_)
        if r: return r
    return r or strand1(off,None,True)
def strand1(off,part_=None,any_=False):
    while True:
        p,n=root()
        if part_=='line' and not(abs(p.x-PX)<.012 and p.y<YB and p.z>1.655): continue
        break
    front=p.y<YB+.006*rnd.gauss(0,1); s='l' if p.x>PX+rnd.gauss(0,.0010) else 'r'; sg=1 if s=='l' else -1
    if front:
        C0=CL[s]; u=clamp((p.y-(-.135))/(YB+.135)); w=rnd.gauss(0,.35); a=Vector((sg*(.004+.006*(1-u)),-.013+.026*u,0))+Vector((rnd.gauss(0,.0035),rnd.gauss(0,.0045),0))        # what grows further forward stays further forward
        T=C0[0]+a*.8; P=walk(p,n,T,off,Vector((sg*1.,-.12,-.10)),stop=.026); n0=len(P)
        if (P[-1]-T).length>.040 and not any_: return None
        end=rnd.uniform(.66,1.03); L=[]
        for k in range(2,28):
            t=k/27*end; c=alongf(C0,min(t,1.)); sq=(1-.55*smooth(.25,1.,t)); L.append(c+a*sq+noise.noise_vector(Vector((p.x*40,p.y*40,t*2.2)))*.0045*smooth(.1,.9,t))
        L=[clear(q,.0035+off*.3) for q in L]; P=P+L
        if not any_ and any(q.y<-.055 and any(((q.x-EY[e][0].x)/.0225)**2+((q.z-EY[e][0].z-.001)/.0185)**2<1 for e in 'lr') for q in P): return None
        for _ in range(9): P=[P[0]]+[(x+y*2+z)/4 for x,y,z in zip(P,P[1:],P[2:])]+[P[-1]]
        Q=even(P,SEG+4); zz=C0[0].z; ts=[clamp((zz-q.z)/(zz-C0[-1].z)) if i/(SEG+4)>.12 and q.z<zz else 0 for i,q in enumerate(Q)]; return Q,hw('hair_00' if s=='l' else 'hair_01',7,ts),'front'
    P=walk(p,n,TIE,min(off,.004),(TIE-p),stop=.020); 
    if (P[-1]-TIE).length>.026 and not any_: return None
    P=P+[TIE.lerp(P[-1],.35),TIE+Vector((0,.004,.003))]
    for _ in range(3): P=[P[0]]+[(x+y*2+z)/4 for x,y,z in zip(P,P[1:],P[2:])]+[P[-1]]
    Q=even(P,SEG-4); return Q,[{'head':1.}]*len(Q),'back'
cnt=collections.Counter()
for q_ in range(2300): P,W_,m=strand(rnd.uniform(.0006,.0050),'line' if q_%6==0 else None); ribbon(P,W_,rnd.uniform(.0014,.0032)*(.6 if q_%6==0 else 1),rnd.random(),q_); cnt[m]+=1; (print(q_,round(time.time()-T0,1),flush=True) if q_%300==0 else 0)
for q_ in range(4200): P,W_,m=strand(rnd.uniform(.0025,.0072)); thread(P,W_,rnd.uniform(.00024,.00042),rnd.random())
for j in range(2600):
    a0,r0=rnd.uniform(0,2*pi),math.sqrt(rnd.random()); end=rnd.uniform(.80,1.04); P=[TIE-(PONY[1]-TIE)*.5]; wb=rnd.uniform(0,50)
    for k in range(1,31):
        t=k/30*end; c=alongf(PONY,min(t,1.)); d=(alongf(PONY,min(t+.03,1.))-alongf(PONY,max(t-.03,0))).normalized(); e1=Vector((1,0,0)); e1=(e1-d*d.x).normalized(); e2=d.cross(e1); R=PR[min(int(min(t,1.)*(len(PR)-1)),len(PR)-2)]; f=min(t,1.)*(len(PR)-1); i=min(int(f),len(PR)-2); R=PR[i]+(PR[i+1]-PR[i])*(f-i); P.append(c+(e1*math.cos(a0)*1.15+e2*math.sin(a0))*R*r0+noise.noise_vector(Vector((wb,t*2.5,0)))*.005*smooth(.2,1,t))
    P=[P[0],P[1]]+[clear(q,.004) if q.z<1.66 else q for q in P[2:]]; Q=even(P,SEG); ts=[clamp((i/SEG-.05)/.95) for i in range(SEG+1)]; W_=hw('hair_02',8,ts); (ribbon(Q,W_,rnd.uniform(.0016,.0034),rnd.random(),j,rt=.4) if j<950 else thread(Q,W_,rnd.uniform(.00026,.00045),rnd.random()))
tube([TIE+Vector((-.006,.010,.006))+(Vector((1,0,0))*math.cos(a)+Vector((0,-.55,.83))*math.sin(a))*.0098 for a in[2*pi*i/24 for i in range(25)]],.0034,{'head':1.},(0,0,0,1),'mask',10,cap=False)
print('hair',dict(cnt))
# ---- brows and lashes: real ones, along the ones she had
SK=BVHTree.FromPolygons(V,[f for f,k,_ in F_ if k in(IX['skin_head'],IX['lid'])])
for s,sg in(('l',1),('r',-1)):
    ez=EY[s][0].z; n_=0
    for _ in range(330):                                                    # the thin arch she had, but grown
        t=rnd.random()**.92; x=.0135+.040*t; z=ez+.0225+.0125*math.sin(pi*min(t,1)**.80*.62)+.0; hw_=.0021*smooth(-.10,.14,t)*(1-.80*smooth(.35,1.02,t)); u=clamp(rnd.gauss(0,.55),-1.3,1.3); hh=SK.ray_cast(Vector((x*sg,-.30,z+u*hw_)),Vector((0,1,0)))
        if not hh[0]: continue
        c,n=hh[0],hh[1] if hh[1].y<0 else -hh[1]; d=Vector((sg*(.5+.6*smooth(0,.3,t)),.2*t,.80*(1-smooth(0,.35,t))+.20-.60*smooth(.40,1.,t)-.35*u)); d=(d-n*d.dot(n)).normalized(); ln=.0052*rnd.uniform(.7,1.1)*(1-.3*t); tube([c+d*ln*k+n*(.0002+.0006*math.sin(pi*k)) for k in(0,.4,.75,1.)],[.00011,.0001,.00007,.00002],{'head':1.},(0,0,0,1),'brow',n=3,cap=False)
for s,sg in(('l',1),('r',-1)):
    m0,hwid,P=EY[s][0],0,[V[i] for i in rim if V[i].x*sg>0]; ex=sorted(P,key=lambda p:p.x*sg); inn,out=ex[0].x*sg,ex[-1].x*sg
    up=collections.defaultdict(lambda:None)
    for p in P:
        k=round((p.x*sg-inn)/(out-inn)*14); up[k]=p if up[k] is None or p.z>up[k].z else up[k]
    T_=[up[k] for k in range(15) if up[k] is not None]; print('lash line',s,len(T_))
    for j in range(150):
        t=rnd.random()**.85; c=along(T_,t); outer=t; ln=(.0042+.0050*outer)*rnd.uniform(.75,1.1); f=Vector((sg*(-.25+1.0*outer),-1.,-.10)).normalized(); Q=[c+Vector((0,-.0003,-.0002))+f*ln*k+Vector((0,0,ln*.85*k*k)) for k in(0,.33,.66,1.)]; tube(Q,[.00016,.00014,.0001,.00003],{'head':1.},(0,0,0,1),'brow',n=3,cap=False)

# ---- dressing shears, in her right hand
Hr=BONES['hand_r']; mid_=BONES['middle_01_r']; DF=(mid_-Hr).normalized(); AC=BONES['index_01_r']-BONES['pinky_01_r']; AC=(AC-DF*AC.dot(DF)).normalized(); PL=AC.cross(DF).normalized(); PL=PL if PL.y<0 else -PL; GR=Hr+DF*.072+PL*.030; AX=(AC*.94+DF*.34).normalized(); SD=(DF-AX*DF.dot(AX)).normalized()          # held across the palm, blades out past her thumb
PIV=GR+AX*.075; BONES['blade']=PIV; PAR['blade']='hand_r'
def half(sd,bone):
    W_={bone:1.}; c=lambda p:(clamp(.10+.5*nz(p*60,sd)),0,.5,1); off=PL*.0016*sd; R=[]
    for t,e,b in [(-.010,-.0065,.0075),(.0,-.0080,.0085),(.020,-.0050,.0088),(.060,-.0022,.0080),(.110,-.0008,.0062),(.150,.0,.0040),(.176,.0006,.0012)]:
        q=PIV+AX*t+off; R.append([vert(x,c(x),W_) for x in(q+SD*sd*e,q+SD*sd*(e*.55+b*.45)+PL*sd*.0014,q+SD*sd*b+PL*sd*.0013,q+SD*sd*b-PL*sd*.0004)])
    for a,b in zip(R,R[1:]):
        for k in range(4): face((a[k],a[(k+1)%4],b[(k+1)%4],b[k]),'steel')
    face(R[0],'steel'); face(R[-1][::-1],'steel'); cc=(.1,0,.5,1)
    tube([PIV-AX*.008-SD*sd*.001+off*.6,PIV-AX*.040-SD*sd*.010+off*.3,PIV-AX*.066-SD*sd*.019],[.0050,.0040,.0036],W_,cc,'steel',10,flat=.75); ct=PIV-AX*.090-SD*sd*.024
    tube([ct+(AX*math.cos(a)*1.28+SD*math.sin(a))*.0175 for a in[2*pi*i/28 for i in range(29)]],.0033,W_,cc,'steel',9,cap=False)
half(1,'hand_r'); half(-1,'blade'); tube([PIV-PL*.0055,PIV+PL*.0055],.0048,{'hand_r':1.},(.3,0,.5,1),'steel',14)
