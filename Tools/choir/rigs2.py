exec(open('/home/claude/choir/rigs.py').read().split("# ---- what stands on the floor")[0]); Z=np.load(N+'_lines.npz'); K=json.load(open(N+'_legs.json')); legs=[[np.array(q) for q in g] for g in K['legs']]; mo=np.array(K['mouth']); hk=sorted(Z.files); X=[]
cut=.10 if N=='b' else .045
def smoothw(M,k=3):
    for _ in range(k): M=.5*M+.5*(Av@M)
    return M
def over(M,Y): s=Y.sum(1); k=np.maximum(s,1); return np.concatenate([M*(1-np.minimum(s,1))[:,None],Y/k[:,None]],1)
if N=='l':
    # the head that hung by itself: D's neck, bent round to it
    i=hk.index('D'); L=Z['D'][:,:3][::-1]; L=L[(Z['D'][::-1][:,3]>.21)]; t,dd=along(L,W); HD=dijkstra(G,indices=[kd.query(Z['D'][0,:3])[1]],limit=.75)[0]; sel=np.isfinite(HD)&(dd<.085)&(t>-.2)&(t<.70*(len(L)-1)); f=T[sel[T].all(1)]; c=np.array([.225,-1.105,.985]); a=np.array([.17,-.74,1.045]); C=np.array([a,a+[.015,-.10,.035],c+[-.01,.13,.055],c]); u=np.linspace(0,1,40)[:,None]; cv=(1-u)**3*C[0]+3*u*(1-u)**2*C[1]+3*u*u*(1-u)*C[2]+u**3*C[3]
    def frame(Q): d_=np.gradient(Q,axis=0); d_/=np.linalg.norm(d_,axis=1)[:,None]; x=np.cross(d_,[1.,0,0]); x/=np.linalg.norm(x,axis=1)[:,None]; return d_,x,np.cross(d_,x)
    def at(Q,F,s): s=np.clip(s,0,len(Q)-1.001); j=s.astype(int); r=(s-j)[:,None]; g=lambda A:A[j]*(1-r)+A[j+1]*r; return g(Q),g(F[0]),g(F[1]),g(F[2])
    FL,FC_=frame(L),frame(cv); vi=np.unique(f); p=W[vi]; s=np.clip(t[vi],0,len(L)-1); q,_,x,y=at(L,FL,s); o=p-q; q2,_,x2,y2=at(cv,FC_,s/(.70*(len(L)-1))*39); np_=q2+x2*(o*x).sum(1)[:,None]*.92+y2*(o*y).sum(1)[:,None]*.92
    m_=-np.ones(n,int); m_[vi]=n+np.arange(len(vi)); newT=m_[f]; owner=np.zeros(n+len(vi)); owner[n:]=1; src=dict(zip(vi.tolist(),range(len(vi)))); tn=s/(len(L)-1)
    # corner data for the drawn mesh: copy whichever drawn corners those were
    lo=np.load(N+'_lo.npz'); LI=lo['I'].astype(int); fk=sel[inv[LI]].all(1); LF=LI[fk]; lv=np.unique(LF); mm=-np.ones(len(inv),int); mm[lv]=len(inv)+np.arange(len(lv)); P2=np.concatenate([lo['P'],np_[[src[k] for k in inv[lv]]].astype(np.float32)]); np.savez(N+'_fix.npz',P=P2,N=np.concatenate([lo['N'],lo['N'][lv]]),U=np.concatenate([lo['U'],lo['U'][lv]]),I=np.concatenate([LI,mm[LF]]))
    inv=np.concatenate([inv,m_[inv[lv]]]); W=np.concatenate([W,np_]); T=np.concatenate([T,newT]); n0,n=n,len(W); np.savez(N+'_weld.npz',W=W,T=T,inv=inv); kd=cKDTree(W); print('neck made of',len(vi),'from',np_.min(0).round(2),np_.max(0).round(2),'line',cv[0].round(2),cv[-1].round(2),'mouth',mo[4].round(2),'t',t[vi].min().round(2),t[vi].max().round(2),len(L),'src',L[0].round(2),L[-1].round(2))
    E=np.unique(np.sort(np.concatenate([T[:,[0,1]],T[:,[1,2]],T[:,[2,0]]]),1),axis=0); Ln=np.linalg.norm(W[E[:,0]]-W[E[:,1]],axis=1); G=coo_matrix((np.r_[Ln,Ln],(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(n,n)).tocsr(); A1=coo_matrix((np.ones(2*len(E)),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(n,n)).tocsr(); Av=diags(1/np.maximum(np.asarray(A1.sum(1)).ravel(),1))@A1
else: lo=np.load(N+'_lo.npz'); np.savez(N+'_fix.npz',**lo); n0=n
low=np.where(W[:,2]<cut)[0]; ix=-np.ones(n,int); ix[low]=np.arange(len(low)); e=E[(ix[E]>=0).all(1)]; k,l=connected_components(coo_matrix((np.ones(len(e)),(ix[e[:,0]],ix[e[:,1]])),shape=(len(low),)*2),directed=False); cs=[low[l==i] for i in range(k)]; cs=[c for c in cs if len(c)>250]; cs.sort(key=lambda c:math.atan2(W[c][:,1].mean(),W[c][:,0].mean()))
FD=np.stack([dijkstra(G,indices=c[::5],min_only=True,limit=1.7) for c in cs]); fl,fm=FD.argmin(0),FD.min(0)
if N=='b':
    zz=W[:,2]; up=ss(.80,1.50,zz); bone('cage',(0,0,.78),'root'); bone('cage_top',(0,.10,1.45),'cage'); sd=ss(.08,.38,np.abs(W[:,0]))*ss(.70,.95,zz)*ss(1.68,1.45,zz)*.8; bone('cage_l',(.05,.30,1.15),'cage'); bone('cage_r',(-.05,.30,1.15),'cage'); M=np.stack([(1-up)*(1-sd),up*(1-sd),sd*(W[:,0]>0),sd*(W[:,0]<=0)],1); names=['cage','cage_top','cage_l','cage_r']
    # what's inside the ribs: anything well within the outermost thing in that direction
    c0=np.array([0,0,1.16]); v=W-c0; r=np.linalg.norm(v,axis=1); th=((np.arctan2(v[:,1],v[:,0])/(2*math.pi))%1*72).astype(int)%72; ph=np.clip((np.arccos(np.clip(v[:,2]/np.maximum(r,1e-6),-1,1))/math.pi*36).astype(int),0,35); box=(zz>.72)&(zz<1.66); R=np.zeros((72,36)); np.maximum.at(R,(th[box],ph[box]),r[box]); R=grey_dilation(R,size=(5,5),mode=('wrap','nearest')); R=gaussian_filter(R,1.,mode=('wrap','nearest')); gap=R[th,ph]-r;
    lung=ss(.035,.075,gap)*ss(.70,.80,zz)*ss(1.62,1.52,zz)*box; front=ss(-.05,-.20,W[:,1])*(np.abs(W[:,0])<.34)*(np.abs(W[:,0])>.035); lung=np.maximum(lung,0); lung=smoothw(lung[:,None],8)[:,0]; lung=ss(.35,.75,lung)
    bone('lung_l',(.27,.05,1.12),'cage'); bone('lung_r',(-.27,.05,1.12),'cage'); s=ss(-.03,.03,W[:,0]); M=over(M,np.stack([lung*s,lung*(1-s)],1)); names+=['lung_l','lung_r']; print('lungs',(lung>.5).mean())
else:
    ys=[.45,.12,-.20,-.50,-.74]; zs=[1.10,1.20,1.22,1.16,1.05]; bone('body',(0,.12,1.12),'root'); M=np.zeros((n,5)); y=np.clip(W[:,1],ys[-1],ys[0]); 
    for i in range(4): m=(y<=ys[i])&(y>=ys[i+1]); t=(ys[i]-y[m])/(ys[i]-ys[i+1]); t=t*t*(3-2*t); M[m,i]=1-t; M[m,i+1]=t
    names=['spine_%02d'%(i+1) for i in range(5)]; bone('spine_02',(0,ys[1],zs[1]),'body'); bone('spine_01',(0,ys[0],zs[0]),'spine_02'); bone('spine_03',(0,ys[2],zs[2]),'spine_02'); bone('spine_04',(0,ys[3],zs[3]),'spine_03'); bone('spine_05',(0,ys[4],zs[4]),'spine_04')
M0,N0=M.copy(),list(names); near=lambda p:max((M0[kd.query(p)[1],j],N0[j]) for j in range(len(N0)) if not N0[j].startswith('lung'))[1]
Y=np.zeros((n,3*len(cs)))
for i,(h,k_,a) in enumerate(legs):
    b=['leg_%02d_%d'%(i+1,j+1) for j in range(3)]; bone(b[0],h,'cage' if N=='b' else near(h)); bone(b[1],k_,b[0]); bone(b[2],a,b[1]); fo=W[cs[i]].mean(0); fo=np.array([fo[0],fo[1],0.]); t,dd=along([h,k_,a,fo],W); m=(fl==i)&np.isfinite(fm); wd=.10 if N=='b' else .13; on=ss(-.34,.10,t)*m*ss(wd*1.6,wd,dd); kn=ss(.80,1.20,t); an_=ss(1.86,2.05,t); sole=m*ss(.17,.08,fm)*(W[:,2]<.12); on=np.maximum(on,sole); kn=np.maximum(kn,sole); an_=np.maximum(an_,sole); Y[:,i*3]=on*(1-kn); Y[:,i*3+1]=on*kn*(1-an_); Y[:,i*3+2]=on*an_; names+=b
M=over(M,smoothw(Y,2))
seg=4 if N=='b' else 3; Y=np.zeros((n,(seg+2)*len(hk))); sv=[kd.query(Z[q][0,:3])[1] for q in hk]; HD=dijkstra(G,indices=sv,limit=1.35); hl,hm=HD.argmin(0),HD.min(0)
for i,q in enumerate(hk):
    L=Z[q][::-1]; m=(hl==i)&np.isfinite(hm); g0=.235 if N=='b' else .15; L=L[L[:,3]>=g0-.02][:,:3]; near_=W[m&(hm<(.16 if N=='b' else .19))]; hc=near_.mean(0)
    if N=='l' and q=='E': L=cv[::2]; m=m|(owner>0)
    c=mo[i]+(np.array([0,.075,.035]) if N=='b' else np.array([0,.085,.075])); rd=np.array([.105,.125,.120]) if N=='b' else np.array([.120,.140,.195]); fw=mo[i]-c; fw[2]=0; fw/=np.linalg.norm(fw); up=np.array([0,0,1.])
    if N=='l': g_=m&(hm<.30)&(W[:,2]<Z[q][0,2]+.09)&(np.abs(W[:,1]-Z[q][0,1]-.09)<.16)&(np.abs(W[:,0]-Z[q][0,0])<.14); c=(W[g_].min(0)+W[g_].max(0))/2; fw=np.array([mo[i][0]-c[0],min(Z[q][0,1]-c[1],-.05),0]); fw/=np.linalg.norm(fw); print(q,c.round(2),np.ptp(W[g_],0).round(2))
    if N=='b': ax=c-L[-1]; ax/=np.linalg.norm(ax); up=ax; fw=mo[i]-c; fw-=ax*(fw@ax); fw/=np.linalg.norm(fw)
    ds=np.r_[0,np.cumsum(np.linalg.norm(np.diff(L,axis=0),axis=1))]; J=np.array([[np.interp(ds[-1]*k_/seg,ds,L[:,a]) for a in range(3)] for k_ in range(seg+1)]); nm=['neck_%s_%d'%(q,k_+1) for k_ in range(seg)]
    for k_ in range(seg): bone(nm[k_],J[k_],near(J[0]) if k_==0 else nm[k_-1])
    bone('head_'+q,J[seg],nm[-1]); bone('jaw_'+q,c+fw*.015-up*(.02 if N=='b' else .035),'head_'+q); face[q]=dict(fwd=fw.tolist(),up=up.tolist(),c=c.tolist(),mouth=mo[i].tolist())
    t,dd=along(J,W); hx=np.linalg.norm((W-c)/rd,axis=1); hw=ss(1.22,.95,hx)
    if N=='b': hw=np.maximum(hw,ss(seg-.35,seg+.10,t)*(dd<.2))
    hw=np.maximum(hw,ss(.205,.165,np.linalg.norm(W-hc,axis=1))*ss(-.02,.02,(W-J[seg])@up+.02)) if N=='b' else np.maximum(hw,ss(.31,.25,np.linalg.norm(W-c,axis=1))*ss(.05,.0,W[:,2]-J[seg][2])*(1-ss(.085,.055,dd)*ss(seg-.15,seg-.45,t)))
    hw=hw*m; on=ss(-.45,.25,t)*m*ss(.19,.10,dd); on=np.maximum(on,hw); rest=on*(1-hw/np.maximum(on,1e-6))
    for k_ in range(seg): Y[:,i*(seg+2)+k_]=rest*(ss(k_-.35,k_+.35,t) if k_ else 1)*(1-ss(k_+.65,k_+1.35,t) if k_<seg-1 else 1)
    lo_=(W-mo[i])@up; jw=ss(.008,-.030,lo_)*ss(.0,.055,(W-c)@fw)*hw; Y[:,i*(seg+2)+seg]=hw-jw; Y[:,i*(seg+2)+seg+1]=jw; names+=nm+['head_'+q,'jaw_'+q]
M=over(M,smoothw(Y,2)); M=smoothw(M,2)
o=np.argsort(-M,1)[:,:8]; w=np.take_along_axis(M,o,1); w[w<.004]=0; w/=np.maximum(w.sum(1,keepdims=True),1e-9); np.savez(N+'_rig.npz',ix=o,w=w); json.dump(dict(names=names,bones={k:v.tolist() for k,v in bones.items()},par=par,face=face),open(N+'_bones.json','w')); print(N,len(bones),'bones',n,'verts')
