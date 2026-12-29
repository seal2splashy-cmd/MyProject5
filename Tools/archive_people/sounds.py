"""the archive: its doors, its tannoy, what's kept in it, and what they give you back. Tools/archive_people/sounds.py [outdir]"""
import sys,numpy as np
sys.argv=['x',(sys.argv+['/home/claude/voice/a/'])[1]]
exec(open('/home/claude/mp5/Tools/smile/voice_smooth.py').read().split("def line(")[0])
R=np.random.default_rng(41)
def T(s): return np.arange(int(s*SR))/SR
def N(s): return R.standard_normal(int(s*SR))
def add(z,x,at,g=1.): i=int(at*SR); n=min(len(x),len(z)-i); z[i:i+n]+=g*x[:n]
def ring(sec,F): t=T(sec); return sum(a*np.exp(-t/d)*np.sin(2*np.pi*f*t+R.uniform(0,6)) for f,d,a in F)
def env(s,p): return np.interp(np.linspace(0,1,int(s*SR)),*zip(*p))
def phase(f): return 2*np.pi*np.cumsum(f)/SR
def throat(s,f0,f1,form,rough=.4,breath=.3,shape=((0,0),(.15,1),(.7,.8),(1,0)),jit=.02):
    """something with lungs: a rough source through three hollows"""
    n=int(s*SR); f=np.interp(np.linspace(0,1,n),[0,.5,1],[f0,(f0+f1)/2*1.04,f1])*(1+jit*G(R.standard_normal(n),500)*28); p=phase(f); src=np.tanh(3*np.sin(p)+1.2*np.sin(p/2+.7)*rough*2)+.5*np.sign(np.sin(p))*rough; src=src*(1+rough*.8*np.sin(p/2))+breath*R.standard_normal(n)*3*(.4+.6*(np.sin(p)>0)); z=sum(a*filt(src,q*.80,q*1.22) for q,a in form); z+=.5*filt(src,None,260); return z*env(s,shape)
# ---------------------------------------------------------------- the building
for v in range(4):                                                              # something in one of the others
    z=np.zeros(int(1.6*SR)); at=.03
    for k in range((1,2,1,3)[v]): add(z,ring(.8,((41+3*v,.18,2.2),(78,.11,1.4),(133,.06,.8),(309,.03,.35),(655,.015,.2)))+0,at,1-.18*k); add(z,filt(N(.09),80,900)*np.exp(-T(.09)/.02),at,1.1); at+=R.uniform(.22,.42)
    put('SW_A_Thump_%02d'%(v+1),hall(z,3.2,.5,0),.85)
for v in range(3):                                                              # five tons on a hinge that hasn't been greased
    s=1.35; t=T(s); f=58+5*v+7*np.sin(2*np.pi*.7*t); g=np.maximum(0,G(N(s),240)*13)**1.4; z=(.8*np.tanh(2.5*np.sin(phase(f)))+.35*np.sin(phase(f*2.01)))*(.6+.4*np.sin(2*np.pi*9*t)); sq=np.sin(phase(np.interp(t,[0,.4,.9,s],[410+30*v,520,470,390])*(1+.02*G(N(s),300)*20)))*g*.5+np.sin(phase(np.interp(t,[0,s],[930,1080+40*v])))*g*.22; z=filt(z,40,420)+sq+.35*filt(N(s),200,2200)*g; put('SW_A_VaultMove_%02d'%(v+1),hall(z*env(s,((0,0),(.12,1),(.8,.9),(1,0))),3.,.42,0),.8)
for v in range(2):
    z=np.zeros(int(3.2*SR)); add(z,ring(2.6,((33+3*v,.55,2.6),(61,.42,2.),(97,.30,1.4),(171,.2,.9),(287,.16,.6),(523,.10,.4),(911,.06,.25))),.02); add(z,filt(N(.22),60,5200)*np.exp(-T(.22)/.03),.02,1.7)
    for k in range(6): add(z,ring(.3,((143+9*k,.05,1.),(690+31*k,.03,.7),(1710,.012,.4))),.34+.055*k,.55)          # and the bolts, one after another
    put('SW_A_Slam_%02d'%(v+1),hall(z,4.2,.55,0),.98)
    z=np.zeros(int(.8*SR)); add(z,filt(N(.12),300,3400)*env(.12,((0,0),(.8,1),(1,0))),0,.4); add(z,ring(.5,((118+9*v,.07,1.5),(311,.04,1.),(1240,.018,.6),(2870,.007,.4))),.11); add(z,filt(N(.03),900,9000)*np.exp(-T(.03)/.005),.11,.9); put('SW_A_Lever_%02d'%(v+1),hall(z,1.4,.26,0),.85)
def bell(k,g=1.): return ring(1.9,((1318*k,.55,1.),(1322.5*k,.5,.8),(2745*k,.34,.7),(4030*k,.2,.45),(5510*k,.12,.3),(7350*k,.07,.2),(660*k,.3,.18)))*g
for v in range(3):
    z=np.zeros(int(2.2*SR)); at=.01
    for q in range((1,2,3)[v]): add(z,bell(1+.004*q),at,1-.2*q); add(z,filt(N(.012),2000,12000),at,.4); at+=R.uniform(.13,.19)
    put('SW_A_Bell_%02d'%(v+1),hall(z,1.8,.22,0),.75)
    s=.5; g=np.maximum(0,G(N(s),160)*11)**1.6; put('SW_A_Paper_%02d'%(v+1),filt(N(s),900,9500)*g*env(s,((0,0),(.1,1),(.7,.6),(1,0))),.45)
def chime():
    z=np.zeros(int(1.5*SR))
    for f,at in ((523.3,0),(415.3,.42)): t=T(1.05); add(z,(np.sin(2*np.pi*f*t)+.35*np.sin(4*np.pi*f*t)+.12*np.sin(6*np.pi*f*t))*np.exp(-t/.33)*np.minimum(1,t/.006),at,.8)
    return z
def horn(x,w=.42,s=2.8): x=filt(x,420,3300,4); x=np.tanh(2.2*x/np.abs(x).max()); return hall(filt(x,420,3600,4)+.012*filt(R.standard_normal(len(x)),500,3000),s,w,0)
def tannoy(name,text): a=talk(text,'en-gb+f4',182,1.18,-.12,.2,126,4,.98); z=np.zeros(int(1.45*SR)+len(a)+int(.3*SR)); add(z,chime(),0,.75); add(z,a,1.45,1.); put(name,horn(z),.78)
tannoy('SW_A_Say_Due_01','Vaults nine, thirty one, seventeen, and five. Overdue. Would whoever has them, please bring them back.'); tannoy('SW_A_Say_Two_01','Returned. Two, still out.'); tannoy('SW_A_Say_One_01','Returned. One, still out.'); tannoy('SW_A_Say_Open_01','Returned. Dispatch is open.'); tannoy('SW_A_Say_All_01','All returned. Thank you, Registrar.')
# ---------------------------------------------------------------- Shuck
for v in range(3):
    s=.24; z=ring(s,((74+6*v,.035,1.7),(139,.02,.9)))+filt(N(s),120,1400)*np.exp(-T(s)/.022)*1.1
    for _ in range(4): add(z,filt(N(.012),1800,7000)*np.exp(-T(.012)/.003),R.uniform(.012,.05),R.uniform(.2,.45))                # claws
    put('SW_A_Paw_%02d'%(v+1),hall(z,.9,.16,0),.8)
    s=1.25; z=filt(N(s),150,1500)*env(s,((0,0),(.22,.8),(.42,.12),(.5,.1),(.72,1),(1,0)))*(1+.5*G(N(s),260)*16); put('SW_A_ShuckBreath_%02d'%(v+1),hall(z+.6*throat(s,46,40,((210,1.),(520,.5)),.8,.2,((0,0),(.5,0),(.72,.7),(1,0))),1.2,.18,0),.7)
    z=throat(2.3,52+4*v,44+3*v,((190,1.3),(430,1.),(880,.45),(1900,.18)),.95,.35,((0,0),(.12,.7),(.55,1),(.85,.7),(1,0)),.05); put('SW_A_ShuckGrowl_%02d'%(v+1),hall(z*(1+.35*np.sin(2*np.pi*23*T(2.3))),1.8,.24,0),.9)
for v in range(2):
    z=np.zeros(int(1.5*SR)); [add(z,throat(.34,155-12*v,92,((330,1.2),(760,1.2),(1500,.8),(2700,.4)),.85,.5,((0,0),(.06,1),(.4,.8),(1,0)),.03)+0,q,g) for q,g in ((.02,1.),(.47,.85))]; put('SW_A_ShuckBark_%02d'%(v+1),hall(np.tanh(z/np.abs(z).max()*2),2.8,.42,0),.97)
    z=np.zeros(int(1.*SR)); add(z,throat(.3,140,100,((400,1.),(900,1.),(1900,.5)),.9,.6,((0,0),(.1,1),(1,0))),0); add(z,filt(N(.05),500,8000)*np.exp(-T(.05)/.007),.17,2.4*np.abs(z).max()); add(z,ring(.2,((190,.02,1.),(1450,.012,1.))),.17,.8*np.abs(z).max()); put('SW_A_ShuckBite_%02d'%(v+1),hall(z,1.,.16,0),.95)
    z=throat(.75,300+40*v,150,((520,1.),(1150,1.),(2300,.5)),.5,.35,((0,0),(.06,1),(.35,.7),(1,0)),.03); put('SW_A_ShuckYelp_%02d'%(v+1),hall(z,2.6,.36,0),.9)
s=5.6; n=int(s*SR); f=np.interp(np.linspace(0,1,n),[0,.12,.3,.75,1],[118,205,232,214,128])*(1+.012*np.sin(2*np.pi*4.6*T(s))*env(s,((0,0),(.3,1),(1,1)))); z=0
for k,(d,g) in enumerate(((1,1.),(1.008,.6),(.503,.5))): p=phase(f*d); q=np.sin(p)+.45*np.sin(2*p)+.28*np.sin(3*p)+.12*np.sin(4*p); z=z+g*q
z=filt(z+.10*filt(N(s),300,2600),120,2300)*env(s,((0,0),(.14,.7),(.35,1),(.78,.75),(1,0))); put('SW_A_ShuckHowl_01',hall(z,5.5,.75,.0),.85)
# ---------------------------------------------------------------- Rawhead: three throats, none of them its own
for v in range(3):
    z=np.zeros(int(2.6*SR)); at=.04
    for k in range(4+v): a=throat(.26,96-5*k,70-3*k,((280,1.2),(640,1.),(1250,.4)),.9,.5,((0,0),(.12,1),(.5,.7),(1,0)),.05); b=throat(.24,141-6*k,110,((420,1.),(980,.8)),.6,.6,((0,0),(.12,1),(1,0)),.05); add(z,a,at,1-.07*k); add(z,b,at+.03,.5); at+=.27+.03*k
    put('SW_A_Rawhead_%02d'%(v+1),hall(z,2.,.26,0),.88)
    s=1.1; g=np.maximum(0,G(N(s),420)*19)**1.3; z=filt(N(s),180,1500)*g*1.2
    for _ in range(9): q=R.uniform(.03,.9); k=.07; add(z,np.sin(phase(np.linspace(R.uniform(240,420),R.uniform(520,900),int(k*SR))))*env(k,((0,0),(.3,1),(1,0))),q,R.uniform(.3,.7))
    put('SW_A_Drink_%02d'%(v+1),hall(z,.9,.14,0),.8)
# ---------------------------------------------------------------- the Caller: a horn's got one note, and it isn't in tune with itself
def tube(x,f=172.,q=9): return hall(sum(g*filt(x,h*f*.93,h*f*1.07) for h,g in ((1,1.),(3,1.2),(5,.9),(7,.6),(9,.35)))*2.2+.30*filt(x,300,2600),2.2,.3,0)
for v in range(3): z=throat(2.7,61+4*v,54+6*v,((172,1.6),(516,1.3),(860,.9),(1204,.5)),.45,.3,((0,0),(.25,.8),(.6,1),(1,0)),.015); put('SW_A_CallerLow_%02d'%(v+1),tube(z),.85)
for v in range(2):
    s=1.7; t=T(s); z=throat(s,176+14*v,150,((516,1.4),(860,1.4),(1204,1.1),(1900,.7),(2900,.5)),.8,.7,((0,0),(.03,1),(.6,.9),(1,0)),.03); z=np.tanh(z/np.abs(z).max()*4); put('SW_A_CallerShout_%02d'%(v+1),hall(tube(z)[:len(z)]*.8+.5*z,3.6,.5,0),.98)
z=filt(N(.95),160,1400)*env(.95,((0,0),(.8,1),(.93,1),(1,0))); put('SW_A_CallerIn_01',tube(z),.8)
def own(x,k=1.): i=np.arange(0,len(x)-1,k); x=np.interp(i,np.arange(len(x)),x); return tube(x)
for v in range(2):
    z=np.zeros(int(1.5*SR)); add(z,filt(N(.5),60,5000)*np.exp(-T(.5)/.035)*2+ring(.5,((95,.06,2.),(210,.04,1.))),.01); put('SW_A_EchoShot_%02d'%(v+1),own(z,.94),.92); z=np.zeros(int(2.*SR)); [add(z,bell(.97),q,g) for q,g in ((.02,1.),(.2+.05*v,.7))]; put('SW_A_EchoBell_%02d'%(v+1),own(z,.96)*.6+.0,.7)
    z=np.zeros(int(1.6*SR)); add(z,np.sin(phase(np.linspace(300,520,int(.7*SR))))*np.maximum(0,G(N(.7),200)*14)*env(.7,((0,0),(.3,1),(1,.2))),.02,.7); add(z,ring(.4,((88,.06,2.),(240,.03,1.)))+0,.80,1.4); put('SW_A_EchoDoor_%02d'%(v+1),own(z),.8)
for v in range(3):
    z=np.zeros(int(2.4*SR)); at=.05
    while at<2.0: add(z,ring(.16,((86,.03,1.6),(190,.018,.8)))+filt(N(.16),200,2800)*np.exp(-T(.16)/.02),at,R.uniform(.7,1.)); at+=(.52,.34,.52)[v]*R.uniform(.96,1.04)
    put('SW_A_EchoSteps_%02d'%(v+1),own(z),.85); put('SW_A_EchoHello_%02d'%(v+1),own(talk(('Hello?','Is anybody there?','Who is that?')[v],'en-gb+m3',112,1.3,.18,.25,104,30+v,1.),1.),.85)
# ---------------------------------------------------------------- the Fetch: you, and backwards
for v in range(3): z=ring(.2,((82,.03,1.4),(176,.018,.7)))+filt(N(.2),200,2400)*np.exp(-T(.2)/.02); put('SW_A_FetchStep_%02d'%(v+1),hall(np.r_[np.zeros(int(.12*SR)),z],1.2,.2,.08),.7)
for v in range(2): s=1.5; z=filt(N(s),260,3200)*env(s,((0,0),(.35,1),(.42,.05),(.55,.05),(.8,.7),(1,0))); put('SW_A_FetchBreath_%02d'%(v+1),hall(z[::-1] if v else z,1.,.14,0),.55)
s=2.4; z=filt(N(s),200,5000)*env(s,((0,0),(.55,.25),(.72,1),(.74,.0),(1,0)))+throat(s,240,90,((500,1.),(1200,1.),(2600,.6)),.7,.5,((0,0),(.4,.2),(.72,1),(.75,0),(1,0)))*.8; add(z,ring(.6,((44,.2,3.),(71,.14,2.))),1.74,1.5); put('SW_A_FetchTouch_01',hall(z,2.6,.4,0),.97)
# ---------------------------------------------------------------- the Hush, once: all of it at once
s=5.; z=np.zeros(int(s*SR))
for k in range(46):
    q=R.uniform(0,2.6); w=R.integers(0,4); g=R.uniform(.3,1.)*np.exp(-q/2.4)
    x=bell(R.uniform(.6,1.4))[:int(.9*SR)] if w==0 else throat(R.uniform(.4,1.3),R.uniform(120,420),R.uniform(90,300),((R.uniform(350,800),1.),(R.uniform(900,2200),.8),(R.uniform(2400,3400),.4)),.6,.4) if w<3 else filt(N(.5),100,5000)*np.exp(-T(.5)/.05)*2
    add(z,x/np.abs(x).max(),q,g)
put('SW_A_HushDies_01',hall(np.tanh(z*.6)*env(s,((0,.7),(.02,1),(.5,.8),(1,0))),4.5,.55,0),.98)
# ---------------------------------------------------------------- the Borrowed: a nice voice, and somebody else's under it
B=["Evening. You're not on my list. That's all right. Neither am I.","I'll walk round with you. I like a walk. I've got the legs for it, now.","Mind the dog. He never liked me. He liked, the other fella.","You've got, ever such good skin.","No need to go in there, is there? The weighing room. There's nothing, in there."]
for i,t_ in enumerate(B):
    for v in range(2): a=talk(t_,'en-gb+m1',104,1.12,-.08,.2,122,50+v,.98); b=talk(t_,'en-gb+m7',104*.985,1.12,-.08,.6,122,70+v,1.07); a,b=fit(a,b); d=int(.028*SR); b=np.r_[np.zeros(d),b][:len(a)]; put('SW_A_Borrowed_%d_%02d'%(i,v+1),hall(a+.30*b,1.5,.18,0),.75)
s=1.9; z=filt(N(s),250,5200)*np.maximum(0,G(N(s),120)*10)**1.2*env(s,((0,0),(.1,1),(.5,1),(1,0)))*1.3; z=z/np.abs(z).max()+throat(s,150,330,((600,1.),(1400,1.),(2700,.6)),.8,.5,((0,0),(.35,.1),(.55,1),(.85,.9),(1,0)))*.5/1.; z/=np.abs(z).max(); put('SW_A_BorrowedOff_01',hall(z,2.4,.34,0),.95)
