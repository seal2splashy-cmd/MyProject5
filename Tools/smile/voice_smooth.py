"""the smiling woman's voice: espeak-ng says it, WORLD takes it apart, and it's put back slower, softer, gliding, with a breath in it"""
import sys,numpy as np,soundfile as sf,pyworld as pw
from scipy.ndimage import gaussian_filter1d as G
from scipy.signal import butter,sosfiltfilt,fftconvolve,resample_poly
src=open('/home/claude/voice/say.py').read().split("def lpc(")[0]; exec(src.replace("import sys","import sys"))
OUT=sys.argv[1] if len(sys.argv)>1 else '/home/claude/voice/new/'; os.makedirs(OUT,exist_ok=True); SR=44100
def filt(x,lo=None,hi=None,o=2):
    if lo: x=sosfiltfilt(butter(o,lo,'high',fs=SR,output='sos'),x)
    if hi: x=sosfiltfilt(butter(o,hi,'low',fs=SR,output='sos'),x)
    return x
def talk(text,voice='en-gb+f2',base=178.,slow=1.28,end=0.,breath=.32,speed=125,seed=1,shift=1.0):
    r=np.random.default_rng(seed); x=words(text,voice,speed,46,30); e=np.where(np.abs(x)>.004)[0]; x=np.r_[np.zeros(900),x[e[0]:e[-1]],np.zeros(1500)]; fs=rate
    f,t=pw.harvest(x,fs,f0_floor=90,f0_ceil=420,frame_period=5.); sp=pw.cheaptrick(x,f,t,fs,f0_floor=90); ap=pw.d4c(x,f,t,fs)
    n=int(len(f)*slow); at=np.linspace(0,len(f)-1,n); i=np.floor(at).astype(int); j=np.minimum(i+1,len(f)-1); k=(at-i)[:,None]
    L=np.log(sp+1e-12); L=G(L[i]*(1-k)+L[j]*k,3.2,axis=0); L=G(L,1.2,axis=1); A=G(ap[i]*(1-k)+ap[j]*k,2.5,axis=0)
    hz=np.linspace(0,fs/2,L.shape[1])
    if shift!=1.: L=np.stack([np.interp(hz/shift,hz,l) for l in L])
    # nothing hard in it: less of the top, a little more chest
    L+=np.log(10)/10*(-4.5*np.clip(np.log2(np.maximum(hz,1)/2600),0,2.)-10*np.exp(-((hz-3100)/500)**2)*.35-3.*np.exp(-((hz-190)/130)**2)+2.*np.exp(-((hz-2900)/900)**2))
    v=(f>0).astype(float); vv=G(v[i]*(1-k[:,0])+v[j]*k[:,0],1.); on=vv>.45
    g=np.where(f>0,np.log(np.maximum(f,1)),np.nan); ok=~np.isnan(g); g=np.interp(np.arange(len(f)),np.where(ok)[0],g[ok]); g=g[i]*(1-k[:,0])+g[j]*k[:,0]; g=G(g,16); g=.24*np.tanh((g-np.median(g[on]))*1.05/.24); u=np.linspace(0,1,n)
    g=g+end*np.clip((u-.55)/.45,0,1)**1.6; sec=np.arange(n)*.005; g+=.010*np.clip((u-.3)/.5,0,1)*np.sin(2*np.pi*4.3*sec+r.uniform(0,6))+.006*G(r.standard_normal(n),40)*9
    F=np.where(on,np.exp(g)*base,0.); br=breath*np.clip(.35+np.maximum(hz,0)/3500,0,1.6); A=np.clip(A+br*(1-A),0,1)
    y=pw.synthesize(F.astype(np.float64),np.exp(L).astype(np.float64).copy(order='C'),A.astype(np.float64).copy(order='C'),fs,5.); y=resample_poly(y,SR//np.gcd(SR,fs),fs//np.gcd(SR,fs)); return y/np.abs(y).max()
def fit(*q): n=max(map(len,q)); return [np.r_[a,np.zeros(n-len(a))] for a in q]
def hall(x,sec=1.5,wet=.2,lead=.0,seed=3):
    r=np.random.default_rng(seed); n=int(sec*SR); ir=filt(r.standard_normal(n),350,3600)*np.exp(-np.linspace(0,8.,n)); a=int(.012*SR); ir[:a]*=np.linspace(0,1,a); ir/=np.sqrt((ir**2).sum()); ir=np.r_[np.zeros(int(.02*SR)),ir]
    pre=int(lead*SR); x=np.r_[np.zeros(pre),x,np.zeros(int(.8*n))]; w=fftconvolve(x,ir)[:len(x)]; y=x+wet*w
    if pre:                                                               # it's in the room before she's said it
        b=fftconvolve(x[::-1],ir)[:len(x)][::-1]; b*=np.interp(np.arange(len(x)),[0,pre,pre+.5*SR],[1,1,0]); y+=wet*1.1*b
    return y
def put(name,y,p=.72):
    y=filt(y,95); y=y/np.abs(y).max()*p; a=int(.02*SR); b=int(.25*SR); y[:a]*=np.linspace(0,1,a); y[-b:]*=np.linspace(1,0,b)**2; sf.write(OUT+name+'.wav',y.astype(np.float32),SR,subtype='PCM_16'); print(name,round(len(y)/SR,2)); return y
def line(name,text,**k):
    for v,(voice,b,sl) in enumerate((('en-gb+f2',252,1.26),('en-gb+f2',238,1.36))):
        k={'shift':1.13,**k}; a=talk(text,voice,b,sl,seed=5+v,**k); under=talk(text,voice,b*1.011,sl,seed=15+v,**{**k,'breath':.5}); near=talk(text,voice,b*1.004,sl,seed=9+v,**{**k,'breath':.9})
        a,under,near=fit(a,under,near); d=int(.021*SR); near=np.r_[np.zeros(d),near][:len(a)]
        put('%s_%02d'%(name,v+1),hall(a+.22*filt(under,300,5000)+.34*filt(near,1200,9000),1.6,.20,.30))
if __name__=='__main__':
    line('SW_Smile_Ask','Am I beautiful?',end=.20,speed=112); line('SW_Smile_Even','Even like this?',end=.24,speed=110); line('SW_Smile_No','No?',end=.26,speed=95); line('SW_Smile_Then','Then you should have one too.',end=-.12,speed=118); line('SW_Smile_Same','Now we match.',end=-.16,speed=106)
    for v in range(2):                                                    # a laugh kept behind the teeth: soft, falling, in no hurry
        r=np.random.default_rng(20+v); z=np.zeros(int(3.2*SR)); at=.0
        for i in range(7+v):
            a=talk('huh','en-gb+f2',335*.955**i,1.0,-.10,.55,150,30+i,1.13); e=np.where(np.abs(a)>.02)[0]; a=a[e[0]:e[-1]][:int(.24*SR)]; w=np.interp(np.linspace(0,1,len(a)),[0,.18,.5,1],[0,1,.6,0]); a=filt(a,None,5200)*w; s=int(at*SR); z[s:s+len(a)]+=a*(1-.085*i); at+=.215+.020*i+r.uniform(-.012,.012)
        put('SW_Smile_Laugh_%02d'%(v+1),hall(z[:int((at+.2)*SR)],1.8,.24,0.),.62)
