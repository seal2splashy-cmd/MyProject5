"""the smiling woman's voice and the rest of her noises. espeak-ng for the words, then the breath put back in and the buzz taken out"""
import ctypes as C,espeakng_loader as L,numpy as np,soundfile as sf,sys,os
from scipy.signal import lfilter,butter,sosfilt,fftconvolve,resample_poly
from scipy.linalg import solve_toeplitz
OUT='/home/claude/mp5/Assets/Audio/'; SR=44100; rng=np.random.default_rng(7)
lib=C.CDLL(L.get_library_path()); rate=lib.espeak_Initialize(2,0,L.get_data_path().encode(),0); print('rate',rate); buf=[]
CB=C.CFUNCTYPE(C.c_int,C.POINTER(C.c_short),C.c_int,C.c_void_p)
def cb(w,n,e):
    if w and n>0: buf.append(np.ctypeslib.as_array(w,(n,)).copy())
    return 0
cbk=CB(cb); lib.espeak_SetSynthCallback(cbk)
def words(t,voice,speed,pitch,rng_=40):
    buf.clear(); r=lib.espeak_SetVoiceByName(voice.encode()); lib.espeak_SetParameter(1,speed,0); lib.espeak_SetParameter(3,pitch,0); lib.espeak_SetParameter(4,rng_,0); b=t.encode(); lib.espeak_Synth(b,len(b)+1,0,1,0,1,None,None); lib.espeak_Synchronize(); return np.concatenate(buf).astype(float)/32768
def bp(x,lo,hi,sr=SR,o=2): return sosfilt(butter(o,[lo,hi],'band',fs=sr,output='sos'),x)
def lpc(x,sr,mix,order=26):
    """the same mouth, but air through it instead of a voice"""
    n=int(.025*sr); h=n//2; w=np.hanning(n); y=np.zeros(len(x)+n); 
    for i in range(0,len(x)-n,h):
        f=x[i:i+n]*w; e=np.sqrt((f**2).mean())
        if e<1e-5: continue
        r=np.correlate(f,f,'full')[n-1:n+order]; r[0]*=1.0005
        a=solve_toeplitz(r[:-1],r[1:]); ex=rng.standard_normal(n); ex=np.append(ex[0],ex[1:]-.55*ex[:-1]); q=lfilter([1],np.r_[1,-a],ex)*w; q*=e/(np.sqrt((q**2).mean())+1e-9); y[i:i+n]+=q*mix+f*(1-mix)
    return y[:len(x)]
def room(x,sec=.5,wet=.16):
    n=int(sec*SR); ir=rng.standard_normal(n)*np.exp(-np.linspace(0,7,n)); ir=bp(ir,300,5000); ir/=np.sqrt((ir**2).sum()); return np.r_[x,np.zeros(n//2)]+wet*fftconvolve(np.r_[x,np.zeros(n//2)],ir)[:len(x)+n//2]
def save(n,x,p=.8,fi=.004,fo=.05):
    x=x/np.abs(x).max()*p; a,b=int(fi*SR),int(fo*SR); x[:a]*=np.linspace(0,1,a); x[-b:]*=np.linspace(1,0,b); sf.write(OUT+n+'.wav',x.astype(np.float32),SR,subtype='PCM_16'); print(n,round(len(x)/SR,2))
def line(name,text,speed=108,pitch=42,mix=.80,k=1):
    for v,(voice,dp,ds) in enumerate((('en-gb+f2',0,0),('en-gb+f4',6,-8))[:2]):
        x=words(text,voice,speed+ds,pitch+dp,34); 
        if rate!=SR: x=resample_poly(x,SR//np.gcd(SR,rate),rate//np.gcd(SR,rate))
        y=lpc(x,SR,mix); lo=lpc(np.interp(np.arange(0,len(x),1/1.0),np.arange(len(x)),x),SR,.97)          # and a second mouth, not quite with it
        d=int(.023*SR); z=np.zeros(len(y)+d); z[:len(y)]+=y; z[d:]+=.42*lo; br=bp(rng.standard_normal(len(z)),2500,9000)*.012*(.4+np.convolve(np.abs(z),np.ones(4000)/4000,'same')/np.abs(z).max()*3); z=sosfilt(butter(2,140,'high',fs=SR,output='sos'),z+br); save('%s_%02d'%(name,v+1),room(np.tanh(z/np.abs(z).max()*1.6)))
line('SW_Smile_Ask','Am I... beautiful?',100); line('SW_Smile_Even','Even... like this?',98); line('SW_Smile_No','No?',95); line('SW_Smile_Then','Then... you should have one, too.',104); line('SW_Smile_Same','Now... we match.',96)
# a laugh with the corners of the mouth missing: the air goes out at the sides
for v in range(2):
    parts=[]; n_=11+2*v
    for i in range(n_):
        x=words('ha','en-gb+f2',150,60-3*i+int(rng.integers(-4,5)),20); x=resample_poly(x,SR//np.gcd(SR,rate),rate//np.gcd(SR,rate)) if rate!=SR else x; x=x[np.abs(x)>1e-3] if False else x; e=np.where(np.abs(x)>.01)[0]; x=x[e[0]:e[-1]]; x=x[:int(.17*SR)]*np.linspace(1,.2,min(len(x),int(.17*SR))); parts+=[lpc(np.r_[x,np.zeros(1400)],SR,.55)*(1-.045*i),np.zeros(int(rng.uniform(.01,.05)*SR))]
    x=np.concatenate(parts); hiss=bp(rng.standard_normal(len(x)),1800,7000)*np.convolve(np.abs(x),np.ones(1200)/1200,'same')*1.1; gur=bp(rng.standard_normal(len(x)),120,500)*(np.sin(2*np.pi*27*np.arange(len(x))/SR)>.2)*np.convolve(np.abs(x),np.ones(3000)/3000,'same')*1.4; save('SW_Smile_Laugh_%02d'%(v+1),room(np.tanh((x+hiss+gur)*2.2),.7,.22))
# shears: two edges past each other, then shut
def ring(fs,ds,n): t=np.arange(n)/SR; return sum(a*np.exp(-t/d)*np.sin(2*np.pi*f*t+rng.uniform(0,6)) for f,d,a in zip(fs,ds,(1,.7,.5,.4,.3,.25)))
for v in range(4):
    n=int(.36*SR); s=int((.085+.02*rng.random())*SR); sc=bp(rng.standard_normal(s),3200,13000)*np.linspace(.25,1,s)**1.5*(1+.5*np.sin(2*np.pi*(190+90*np.linspace(0,1,s))*np.arange(s)/SR)); x=np.zeros(n+s); x[:s]+=sc*.55; f0=rng.uniform(2700,3200); x[s:]+=ring([f0,f0*1.51,f0*2.13,f0*2.83,f0*3.4,f0*.52],[.05,.035,.03,.02,.015,.02],n)*.42; cl=bp(rng.standard_normal(260),1500,15000)*np.exp(-np.linspace(0,6,260)); x[s:s+260]+=cl*1.2; save('SW_Smile_Snip_%02d'%(v+1),x,.75)
# heels on tile: a small hard point, and the hollow of the shoe over it
for v in range(4):
    n=int(.22*SR); t=np.arange(n)/SR; x=bp(rng.standard_normal(n),900,9000)*np.exp(-t/.0035)*1.3; x+=ring([rng.uniform(1050,1250),rng.uniform(1750,2050),rng.uniform(2900,3300),rng.uniform(240,300)],[.013,.009,.006,.02],n)*.75; d=int(rng.uniform(.045,.06)*SR); x[d:]+=(bp(rng.standard_normal(n-d),300,3500)*np.exp(-np.arange(n-d)/SR/.007))*.28; save('SW_Smile_Heel_%02d'%(v+1),room(x,.35,.10),.8,.0005)
