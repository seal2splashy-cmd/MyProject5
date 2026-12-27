"""the voice in the next cubicle, the knocks, the water: Tools/quarters_people/sounds.py"""
import sys,numpy as np
sys.argv=['x','/home/claude/voice/q/']
exec(open('/home/claude/mp5/Tools/smile/voice_smooth.py').read().split("def line(")[0])
R=np.random.default_rng(11)
def T(s): return np.arange(int(s*SR))/SR
def N(s): return R.standard_normal(int(s*SR))
def add(z,x,at,g=1.): i=int(at*SR); n=min(len(x),len(z)-i); z[i:i+n]+=g*x[:n]
# --- him: low, close to the wall, too polite
def say(name,text,**k):
    for v,(b,sl) in enumerate(((104,1.34),(98,1.42))):
        k2={'shift':.93,'breath':.40,**k}; a=talk(text,'en-gb+m3',b,sl,seed=3+v,**k2); u=talk(text,'en-gb+m3',b*1.5,sl,seed=8+v,**{**k2,'breath':.95}); a,u=fit(a,u)
        x=filt(a,110,3400)+.30*filt(u,900,6000)                                 # and a whisper with it, not quite his
        put('%s_%02d'%(name,v+1),hall(x,.9,.34,.12),.74)
say('SW_Q_Paper_Ask','Red paper, ... or, blue?',end=.18,speed=108); say('SW_Q_Paper_Again','Red? Or blue?',end=.16,speed=100); say('SW_Q_Paper_Neither','Neither, then.',end=-.16,speed=104); say('SW_Q_Paper_Good','Good choice.',end=-.12,speed=104)
say('SW_Q_Paper_Tip',"Don't turn your back, on the wardrobes.",end=-.14,speed=112)
# --- a knuckle, or a pick handle, on board with a hollow behind it
for v in range(3):
    t=T(.55); z=np.zeros(len(t))
    for f,d,a in ((118,.060,1.),(196,.045,.8),(327,.030,.55),(540,.018,.4),(905,.011,.3),(1480,.007,.2)): z+=a*np.exp(-t/d)*np.sin(2*np.pi*f*(1+.02*R.standard_normal())*t+R.uniform(0,6))
    c=N(.012)*np.exp(-T(.012)/.0025); add(z,filt(np.r_[c,np.zeros(400)],600,6000),0,.7); put('SW_Q_Knock_%02d'%(v+1),hall(z,.5,.16,0),.82)
# --- water with somebody in it
def bubbles(sec,n,lo,hi,big):
    z=np.zeros(int(sec*SR)); 
    for _ in range(n):
        f=np.exp(R.uniform(np.log(lo),np.log(hi))); d=R.uniform(.02,.09)*(300/f)**.5*big; t=T(min(d*5,.5)); add(z,np.sin(2*np.pi*(f*t+f*.55*t*t/d*.25))*np.exp(-t/d)*np.minimum(1,t/.003),R.uniform(0,sec*.86),R.uniform(.2,1.)*(300/f)**.4)
    return z
for v in range(2):
    z=bubbles(1.9,70,110,900,1.4); g=talk('urrh, uh','en-gb+m7',74+8*v,1.9,-.2,.5,110,5+v,.86); g=g/np.abs(g).max(); m=1+.8*np.sin(2*np.pi*(11+3*v)*np.arange(len(g))/SR+2*np.sin(2*np.pi*2.3*np.arange(len(g))/SR)); add(z,filt(g*m,60,900)*3.2,.12,1.); put('SW_Q_Gurgle_%02d'%(v+1),hall(filt(z,60,2600),1.6,.22,0),.8)
for v in range(2):
    t=T(1.9); e=np.exp(-t/.26)*np.minimum(1,t/.008)+.35*np.exp(-((t-.42)/.16)**2); z=filt(N(1.9),180,5200)*e*1.1+filt(N(1.9),50,260)*np.exp(-t/.13)*2.; z+=.8*bubbles(1.9,110,260,2400,.7)*np.clip(1.2-t,0,1); put('SW_Q_Splash_%02d'%(v+1),hall(z,2.2,.26,0),.9)
# --- the chain. An old cistern, all at once
t=T(5.2); e=np.interp(t,[0,.05,.35,2.4,3.6,5.2],[0,.5,1,.8,.25,0]); z=filt(N(5.2),120,2600)*e; w=filt(N(5.2),300,900)*(1+.6*np.sin(2*np.pi*6.1*t))*np.interp(t,[0,2.2,3.1,4.2,5.2],[0,.1,1.2,.5,0]); z=z+w; k=T(.12); add(z,np.sin(2*np.pi*420*k)*np.exp(-k/.02)*2.4,.0); put('SW_Q_Flush_01',hall(z,.8,.24,0),.8)
# --- wet paper, a man's height of it
for v in range(2):
    t=T(1.2); g=np.maximum(0,G(N(1.2),60)*8)**1.4; z=filt(N(1.2),700,8000)*(g*np.interp(t,[0,.05,.8,1.2],[0,1,.7,0])); z+=.5*filt(N(1.2),150,900)*g*np.interp(t,[0,.1,.6,1.2],[0,1,.3,0]); put('SW_Q_Rip_%02d'%(v+1),hall(z,.6,.18,0),.85)
