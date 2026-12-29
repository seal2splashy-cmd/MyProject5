"""the chapel: four people talking through wool, and one who's borrowed what they said.   python Tools/quarters_people/sounds_chapel.py -> /home/claude/voice/h/"""
import sys,os,numpy as np
sys.argv=['x','/home/claude/voice/h/']; os.makedirs(sys.argv[1],exist_ok=True)
exec(open('/home/claude/mp5/Tools/smile/voice_smooth.py').read().split("def line(")[0])
R=np.random.default_rng(23)
def T(s): return np.arange(int(s*SR))/SR
def N(s): return R.standard_normal(int(s*SR))
def add(z,x,at,g=1.): i=int(at*SR); n=min(len(x),len(z)-i); z[i:i+n]+=g*x[:n]
def wool(x,top=2100): return filt(x,130,top)+.10*filt(x,top,4200)            # through a blanket
WHO=[('en-gb+f4',186,1.24,1.02,.42),('en-gb+m1',98,1.22,.97,.34),('en-gb+f2',226,1.30,1.05,.46),('en-gb+m7',121,1.20,1.0,.38)]
A=["Don't take it off me. It learns faces.","Keep that light down, would you.","Is it dark yet? I can't tell, under here.","We said we'd sit still, until somebody came."]
B=["I counted us, this morning. I got four. Then, I got five.","Twenty years, I did the sheets here.","My sister used to hold my sleeve, like that.","One of us never coughs. I've been listening."]
Z=["Is it gone? I'll keep this on a bit longer, I think.","Have this. It's no use to me.","I sat next to it. All that time, I sat next to it.","There's worse than him upstairs. Keep the lights off, up there."]
def say(name,text,w,sp=118,end=-.10,**k):
    v,b,sl,sh,br=w; q=dict(shift=sh,breath=br,speed=sp,end=end); q.update(k); a=talk(text,v,b,sl,seed=5,**q); u=talk(text,v,b*1.006,sl,seed=9,**{**q,'breath':.9}); a,u=fit(a,u); put(name+'_01',hall(wool(a+.2*u),1.6,.22,0.),.72)
for i,w in enumerate(WHO):
    say('SW_Q_Hood_%d_A'%i,A[i],w); say('SW_Q_Hood_%d_B'%i,B[i],w); say('SW_Q_Hood_%d_T'%i,Z[i],w,112)
    v,b,sl,sh,br=w; say('SW_Q_Hood_4_B%d'%i,B[i],(v,b*.94,sl*1.10,sh*.955,.12),106,.05)       # nearly
say('SW_Q_Hood_4_A',"We're all, so glad you came.",('en-gb+m3',112,1.36,.99,.14),104,.10)
# coughing, crying, all under wool
for v in range(3):
    z=np.zeros(int(1.5*SR)); at=.02
    for k in range(2+v%2):
        n=T(.26); e=np.exp(-n/.055)*np.minimum(1,n/.004)+.25*np.exp(-((n-.13)/.05)**2); x=filt(N(.26),260,2600)*e*1.3+filt(N(.26),90,320)*np.exp(-n/.04)*1.6; x+=.5*np.sin(2*np.pi*(150-160*n)*n)*np.exp(-n/.05); add(z,x,at,1.-.22*k); at+=R.uniform(.24,.36)
    put('SW_Q_Hood_Cough_%02d'%(v+1),hall(wool(z,1900),1.2,.20,0),.7)
for v in range(2):
    z=np.zeros(int(3.6*SR)); at=.05
    for k in range(6):
        a=talk('huh','en-gb+f4',210*(1+.05*R.standard_normal())*.98**k,1.1,-.25,.62,140,40+k+9*v,1.0); e=np.where(np.abs(a)>.02)[0]; a=a[e[0]:e[-1]][:int(.30*SR)]; a=a*np.interp(np.linspace(0,1,len(a)),[0,.15,.5,1],[0,1,.6,0]); add(z,a,at,.9-.09*k); i=filt(N(.3),700,3600)*np.interp(T(.3),[0,.12,.3],[0,.30,0]); add(z,i,at+.30,.6); at+=R.uniform(.40,.62)
    put('SW_Q_Hood_Sob_%02d'%(v+1),hall(wool(z,1800),1.6,.24,0),.6)
for v in range(2):
    a=talk('naaah! aaah!',('en-gb+f4','en-gb+m1')[v],(330,205)[v],1.7,.12,.35,120,60+v,1.03); t=np.arange(len(a))/SR; a=np.tanh(a*2.6)*(1+.2*np.sin(2*np.pi*27*t)); put('SW_Q_Hood_Scream_%02d'%(v+1),hall(wool(a,2600),2.,.26,0),.92)
    g=np.maximum(0,G(N(.9),70)*9)**1.2; t=T(.9); put('SW_Q_Hood_Shift_%02d'%(v+1),hall(filt(N(.9),240,2400)*g*np.interp(t,[0,.15,.6,.9],[0,1,.6,0]),.8,.16,0),.5)
    t=T(1.3); z=filt(N(1.3),200,5200)*np.interp(t,[0,.05,.22,.5,1.3],[0,1,.5,.18,0])*(1+.7*G(N(1.3),180)*13)+filt(N(1.3),40,160)*np.exp(-((t-.10)/.05)**2)*2.2; put('SW_Q_Hood_Off_%02d'%(v+1),hall(z,1.6,.24,0),.9)
    # the one inside him: small, shut in, and it isn't his voice
    a=talk(('no! please!','let me out!')[v],'en-gb+m1',165,1.25,.10,.4,140,80+v,1.12); a=np.tanh(a*2); d=int(.013*SR); c=np.r_[np.zeros(d),a][:len(a)]; put('SW_Q_Hood_Inner_%02d'%(v+1),hall(filt(a+.8*c,240,1500),.6,.2,0),.85)
