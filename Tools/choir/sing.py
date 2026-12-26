"""the Choir's voices. espeak-ng holds a vowel, WORLD takes the mouth off it, and seven of those mouths sing: one loop each, 16 s, all in time.
Then everything else it does with them.   python3 sing.py <out folder>"""
import sys,os,numpy as np,soundfile as sf,pyworld as pw
from scipy.ndimage import gaussian_filter1d as G
from scipy.signal import butter,sosfiltfilt,fftconvolve,resample_poly
exec(open('/home/claude/voice/say.py').read().split("def lpc(")[0])                 # words(): espeak-ng to a waveform
OUT=sys.argv[1]; os.makedirs(OUT,exist_ok=True); SR=44100; FS=22050; LOOP=16.
def filt(x,lo=None,hi=None,o=2):
    if lo: x=sosfiltfilt(butter(o,lo,'high',fs=SR,output='sos'),x)
    if hi: x=sosfiltfilt(butter(o,hi,'low',fs=SR,output='sos'),x)
    return x
def mouth(text,voice):
    x=words(text,voice,70,50,40); fs=rate; x=np.asarray(x,float); f,t=pw.harvest(x,fs,f0_floor=70,f0_ceil=420,frame_period=5.); sp=pw.cheaptrick(x,f,t,fs,f0_floor=70,fft_size=1024); e=sp.sum(1)*(f>0); i=np.where(e>np.percentile(e[f>0],55))[0]; L=np.log(sp[i]+1e-12).mean(0); L-=L.max(); return np.interp(np.linspace(0,FS/2,513),np.linspace(0,fs/2,len(L)),L)
V={}
def vowel(v,k):
    if (v,k) not in V: V[v,k]=mouth(dict(a='[[A:A:]]',o='[[O:O:]]',u='[[u:u:]]',m='[[mm@m]]',e='[[3:3:]]')[k],v)
    return V[v,k]
def st(n): return 2.**(n/12.)
def voice(who,f0,mix,air,shift,seed):
    """f0 (Hz), mix {vowel: weight} and air (0..1), all per 5 ms"""
    r=np.random.default_rng(seed); n=len(f0); hz=np.linspace(0,FS/2,513); w=sum(mix.values()); L=sum(m[:,None]/w[:,None]*vowel(who,k)[None] for k,m in mix.items()); L=np.stack([np.interp(hz/shift,hz,l) for l in L]) if abs(shift-1)>1e-3 else L
    L=L-1.2*np.clip(np.log2(np.maximum(hz,1)/3000),0,2); A=np.clip(.02+air[:,None]*np.clip(.25+hz/3500,0,1.4)[None],0,1); A[:,hz>6500]=np.maximum(A[:,hz>6500],.6)
    y=pw.synthesize(f0.astype(np.float64),np.exp(L).astype(np.float64).copy(order='C'),A.astype(np.float64).copy(order='C'),FS,5.); y=resample_poly(y,2,1); return y/np.sqrt((y**2).mean()+1e-12)
def room(sec=2.6,seed=3): r=np.random.default_rng(seed); n=int(sec*SR); ir=filt(r.standard_normal(n),180,3000)*np.exp(-np.linspace(0,7.5,n)); a=int(.02*SR); ir[:a]*=np.linspace(0,1,a); return ir/np.sqrt((ir**2).sum())
def hall(x,wet=.25,sec=2.6): ir=room(sec); return np.r_[x,np.zeros(int(.6*len(ir)))]+wet*fftconvolve(x,ir)[:len(x)+int(.6*len(ir))]
def put(name,y,p=.72,fade=True):
    y=filt(y,38); y=y/np.abs(y).max()*p
    if fade: a=int(.004*SR); b=min(int(.3*SR),len(y)//4); y[:a]*=np.linspace(0,1,a); y[-b:]*=np.linspace(1,0,b)**2
    sf.write(OUT+'/'+name+'.wav',y.astype(np.float32),SR,subtype='PCM_16'); print(name,round(len(y)/SR,2),'rms %.3f'%np.sqrt((y**2).mean())); return y
WHO=[('en-gb+m3',.86),('en-gb+m1',.96),('en-gb+m2',1.),('en-gb+f3',.94),('en-gb+f2',1.04),('en-gb+f2',1.12),('en-gb+f4',1.24)]
#      each part, in semitones from D3, four seconds a chord: D minor, something else over the D, D minor, and one that shouldn't be there
PART=[(-12,-12,-12,-13),(-5,-4,-5,-7),(0,1,0,2),(3,5,3,5),(7,8,7,8),(12,13,15,14),(19,17,19,20)]
D3=146.83
def loops():
    n=int(LOOP/.005); t=np.arange(n)*.005; per=lambda k,p: np.sin(2*np.pi*k*t/LOOP+p)
    for i,(who,sh) in enumerate(WHO):
        r=np.random.default_rng(100+i); P=np.array(PART[i],float); g=np.zeros(n); late=.12*r.uniform(-1,1)
        for c in range(4): g[((t+late)%LOOP//4).astype(int)==c]=P[c]
        g=G(g,34,mode='wrap'); drift=sum(per(k,r.uniform(0,6))*r.uniform(.02,.07) for k in (3,5,7,11,17)); vib=.16*np.clip(.5+.5*per(4,r.uniform(0,6)),0,1)*np.sin(2*np.pi*round(5.1*LOOP+i)*t/LOOP)
        f=D3*st(g+drift+vib); a=.5+.5*per(3,r.uniform(0,6)); b=.5+.5*per(5,r.uniform(0,6)); m=np.clip(per(2,r.uniform(0,6))*1.5,0,1); mix=dict(a=.1+a*b,o=.2+a*(1-b),u=.15+(1-a),m=.05+1.3*m); air=.10+.10*b
        wr=int(1.6/.005); cat=lambda z: np.r_[z[-wr:],z,z[:wr]]                                 # sung past both ends, then joined where it's the same
        y=voice(who,cat(f),{k:cat(z) for k,z in mix.items()},cat(air),sh,7+i)+.55*voice(who,cat(f)*st(.09),{k:cat(z) for k,z in mix.items()},cat(air+.1),sh*1.02,70+i)
        N=int(LOOP*SR); w=int(1.6*SR); x=y[w:w+N].copy(); k=int(.35*SR); u=np.linspace(0,1,k); x[:k]=x[:k]*np.sqrt(u)+y[w+N:w+N+k]*np.sqrt(1-u)
        lv=np.repeat(.62+.38*np.clip(.5+.5*per(4,r.uniform(0,6)),0,1),int(.005*SR)+1)[:N]; lv=np.interp(np.arange(N)/SR,t,.62+.38*np.clip(.5+.5*per(4,r.uniform(0,6)),0,1)); x*=lv
        ir=room(3.2,5); X=np.fft.irfft(np.fft.rfft(x)*np.fft.rfft(ir,N),N); x=x/x.std()+.42*X/X.std(); x=filt(np.r_[x[-SR:],x,x[:SR]],70 if i<2 else 120,6500)[SR:-SR]; put('SW_Choir_Voice_%02d_Loop'%(i+1),x,.60,False)
def many(fs,sec,shape,vow,air=.15,rough=0.,seed=0,who=None):
    """several of them at once. fs: starting pitches; shape(u, k): semitones over it"""
    n=int(sec/.005); u=np.linspace(0,1,n); z=0
    for k,f in enumerate(fs):
        r=np.random.default_rng(seed*50+k); w,sh=WHO[who[k] if who else k%7]; F=f*st(shape(u,k)+.5*G(r.standard_normal(n),9)+rough*2.2*G(r.standard_normal(n),1.2)); y=voice(w,F,{q:np.maximum(1e-3,np.interp(u,*c)) for q,c in vow.items()},np.full(n,air),sh*r.uniform(.97,1.05),seed*90+k)
        if rough: y*=1+rough*.8*np.sin(2*np.pi*np.cumsum(np.repeat(F,221)[:len(y)] if len(F)*221>=len(y) else np.interp(np.arange(len(y))/SR,u*sec,F))/SR*.5+r.uniform(0,6))
        d=int(r.uniform(0,.035)*SR); z=z+np.r_[np.zeros(d),y][:len(y)]*r.uniform(.7,1)
    return z/np.abs(z).max()
def env(x,pts,secs): return x*np.interp(np.arange(len(x))/SR,secs,pts)
def breath(sec,seed,cen=(700,1500,2700),bw=.18):
    r=np.random.default_rng(seed); x=r.standard_normal(int(sec*SR)); return sum(filt(x,c*(1-bw),c*(1+bw))/(1+j*.6) for j,c in enumerate(cen))
def wet(sec,rate_,seed,lo=140,hi=1900):
    r=np.random.default_rng(seed); z=np.zeros(int(sec*SR)+4000)
    for _ in range(int(sec*rate_)):
        m=int(r.uniform(.006,.05)*SR); s=r.integers(0,int(sec*SR)-m if int(sec*SR)>m else 1); q=np.arange(m)/SR; f=r.uniform(lo,hi)*np.exp(q*r.uniform(-9,14)); z[s:s+m]+=np.sin(2*np.pi*np.cumsum(f)/SR)*np.hanning(m)*r.uniform(.1,1)**2
    return z[:int(sec*SR)]
sat=lambda x,k: np.tanh(x*k)/np.tanh(k)
def rest():
    for v in range(2):                                                                     # a piece comes off: they all feel it
        a=env(breath(.34,v+1),[0,.3,1,0],[0,.1,.3,.34]); a/=np.abs(a).max(); b=many([300*(1+.06*v),377,445,590,800],.85,lambda u,k:2.5*np.sin(np.pi*np.minimum(u*2.2,1))-7*np.clip(u-.35,0,1),dict(a=([0,1],[1,.6]),e=([0,1],[.2,.8])),.22,.35,3+v,[2,3,4,5,6]); b=env(b,[0,1,.8,0],[0,.05,.45,.85]); put('SW_Choir_Gasp_%02d'%(v+1),hall(np.r_[.5*a,b],.30))
    n=3.05; r=np.random.default_rng(5); x=breath(n,9,(420,1100,2300,3800),.22); x/=np.abs(x).max(); w=many([196,233,277,311,415],n,lambda u,k:9*u**2+k*.3,dict(u=([0,1],[1,.3]),a=([0,1],[.1,1])),.75,.12,6,[2,3,4,5,6]); u=np.linspace(0,1,len(x)); W=np.zeros(len(x)); W[:len(w)]=w[:len(x)]; cr=wet(n,60,11,90,700); lowp=filt(np.random.default_rng(8).standard_normal(len(x)),28,75); lowp/=np.abs(lowp).max(); flut=1+.35*np.sin(2*np.pi*(13+11*u)*np.arange(len(x))/SR)
    y=x*(.10+.95*u**1.7)*flut+.34*W*u**1.5+.16*cr/np.abs(cr).max()*(.4+u)+.55*lowp*u**2; y[-int(.05*SR):]*=np.linspace(1,0,int(.05*SR)); put('SW_Choir_Inhale_01',hall(y,.16,1.4),.80)
    s=1.75; z=many([392,523,622,740,831,932,1047,466,555,698],s,lambda u,k:4*np.minimum(u*9,1)-4-3.5*np.clip(u-.72,0,1)*3+.5*np.sin(u*40+k),dict(a=([0,1],[1,1]),e=([0,1],[.4,.8])),.22,.42,9); lo=many([98,131,185],s,lambda u,k:2*u-1,dict(a=([0,1],[1,1])),.3,.6,12,[0,1,2]); m=min(len(z),len(lo)); z=z[:m]+.75*lo[:m]; nz=breath(s,21,(900,1900,3200,5200),.3)[:m]; nz=np.r_[nz,np.zeros(m-len(nz))]; z=sat(z+.17*nz/np.abs(nz).max(),2.6); z=env(z,[0,1,1,.75,0],[0,.03,1.2,1.5,1.75]); put('SW_Choir_Scream_01',hall(z,.42,3.4),.95)
    r=np.random.default_rng(31); m=int(1.9*SR); t=np.arange(m)/SR; p=np.sin(2*np.pi*(150*np.exp(-t*26)+42)*t)*np.exp(-t*13)*1.2+filt(r.standard_normal(m),200,7000)*np.exp(-t*60)*.8+.9*wet(1.9,70,33)*np.exp(-t*2.2)+.42*breath(1.9,34,(600,1300,2500),.12)*np.exp(-t*2.6)*(1+.6*np.sin(2*np.pi*(31-9*t)*t)); put('SW_Choir_Burst_01',hall(sat(p,1.8),.22),.92)
    m=int(3.3*SR); t=np.arange(m)/SR; e=np.interp(t,[0,.4,1.2,2.3,3.3],[.15,.6,1,.7,0]); st_=filt(np.random.default_rng(41).standard_normal(m),120,900)*(.5+.5*np.sin(2*np.pi*np.cumsum(5+6*np.interp(t,[0,3.3],[0,1]))/SR))**3; mo=many([110,139,165,208,247],3.3,lambda u,k:-5*u-2*u**3,dict(m=([0,1],[1,.3]),o=([0,1],[.1,1])),.35,.25,14,[0,1,2,3,4]); mo=np.r_[mo,np.zeros(max(0,m-len(mo)))][:m]; put('SW_Choir_Slide_01',hall(e*(1.1*wet(3.3,120,43,80,900)+1.3*st_)+.30*mo*np.interp(t,[0,.5,2.6,3.3],[0,1,.7,0]),.22),.85)
    for v in range(2):                                                                     # it has you: they close up round one note
        k=.9+.1*v; z=many([D3*k*st(q) for q in (0,3,7,12,15,19)],1.9,lambda u,j,q=(0,3,7,12,15,19):(np.array(6.)-q[j])*np.clip(u*1.5,0,1)**1.5+(j-2.5)*.35,dict(m=([0,.3],[1,.05]),a=([0,.35,1],[.05,1,1])),.18,.18,16+v,[1,2,3,4,5,6]); put('SW_Choir_Hold_%02d'%(v+1),hall(env(z,[0,.35,1,1,0],[0,.4,1.1,1.6,1.9]),.30),.85)
    for v in range(3):
        z=many([(620,430,760)[v]],.62,lambda u,k:5*np.minimum(u*6,1)-2*u,dict(a=([0,1],[1,.5]),e=([0,1],[.3,1])),.3,.7,20+v,[(4,2,6)[v]]); z=env(z,[0,1,1,0],[0,.03,.40,.44]); m=int(1.2*SR); g=np.zeros(m); g[:len(z)]=sat(z,1.8); t=np.arange(m)/SR; g+=.7*wet(1.2,75,60+v,90,620)*np.interp(t,[0,.36,.46,1.2],[0,.1,1,0]); put('SW_Choir_HeadOff_%02d'%(v+1),hall(g,.22),.88)
    for v in range(5):
        r=np.random.default_rng(70+v); m=int(.26*SR); t=np.arange(m)/SR; y=filt(r.standard_normal(m),260,2100+300*v)*np.exp(-t*(58+7*v))+.9*np.sin(2*np.pi*(88+9*v)*np.exp(-t*7)*t)*np.exp(-t*34)+.25*filt(r.standard_normal(m),1800,5200)*np.exp(-t*150)+.25*wet(.26,40,80+v,200,1200)*np.exp(-t*16); put('SW_Choir_Hand_%02d'%(v+1),y,.62)
    for v in range(2):
        z=many([185*st(v),233,277,370,466,554,740],1.15,lambda u,k:7*np.minimum(u*3,1)-1.5*u+.4*k*u,dict(o=([0,.4],[1,.1]),a=([0,.3,1],[.1,1,1])),.25,.6,26+v,[0,1,2,3,4,5,6]); put('SW_Choir_Hunt_%02d'%(v+1),hall(env(sat(z,1.7),[0,1,1,0],[0,.10,.75,1.15]),.34),.90)
    z=many([D3*st(q) for q in (-12,-5,0,3,7,12,19)],4.4,lambda u,k:-13*np.clip(u*(1.15-.05*k)-.12,0,1)**1.4,dict(o=([0,1],[1,.4]),u=([0,1],[.2,1]),m=([0,1],[.05,1])),.35,.12,40,[0,1,2,3,4,5,6]); put('SW_Choir_End_01',hall(env(z,[0,1,.7,.25,0],[0,.15,1.8,3.4,4.4]),.45,3.4),.80)
if __name__=='__main__': loops(); rest()
