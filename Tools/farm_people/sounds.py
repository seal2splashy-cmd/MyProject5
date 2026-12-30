"""the farm: its tannoy, its lamps, what grows there and who tends it. Tools/farm_people/sounds.py [outdir]"""
import sys,numpy as np
sys.argv=['x',(sys.argv+['/home/claude/voice/f/'])[1]]
exec(open('/home/claude/mp5/Tools/smile/voice_smooth.py').read().split("def line(")[0])
R=np.random.default_rng(23)
def T(s): return np.arange(int(s*SR))/SR
def N(s): return R.standard_normal(int(s*SR))
def add(z,x,at,g=1.): i=int(at*SR); n=min(len(x),len(z)-i); z[i:i+n]+=g*x[:n]
def ring(sec,F): t=T(sec); return sum(a*np.exp(-t/d)*np.sin(2*np.pi*f*t+R.uniform(0,6)) for f,d,a in F)
# --- the tannoy: two notes, then her. She's reading it off a card
def chime():
    z=np.zeros(int(1.5*SR))
    for f,at in ((659.3,0),(523.3,.42)): t=T(1.05); add(z,(np.sin(2*np.pi*f*t)+.35*np.sin(4*np.pi*f*t)+.12*np.sin(6*np.pi*f*t))*np.exp(-t/.33)*np.minimum(1,t/.006),at,.8)
    return z
def horn(x): x=filt(x,420,3300,4); x=np.tanh(2.2*x/np.abs(x).max()); return hall(filt(x,420,3600,4)+.012*filt(R.standard_normal(len(x)),500,3000),2.4,.42,0)
def say(name,text,end=-.12): a=talk(text,'en-gb+f2',206,1.16,end,.18,128,4,1.0); z=np.zeros(int(1.45*SR)+len(a)+int(.3*SR)); add(z,chime(),0,.75); add(z,a,1.45,1.); put(name,horn(z),.78)
OFF=dict(A='Hall, A. Lights out. Good night, hands.',B='Hall, B. Lights out. Rest now, hearts.',C='Hall, C. Lights out. Mind the skins.',D="Hall, D. Lights out. They can't hear you now.")
ON=dict(A='Hall, A. Good morning.',B='Hall, B. Good morning.',C='Hall, C. Good morning.',D='Hall, D. Good morning. Keep your voice down.')
for k in 'ABCD': say('SW_F_Say_Off%s_01'%k,OFF[k]); say('SW_F_Say_On%s_01'%k,ON[k],.06)
say('SW_F_Say_Dark_01','Nothing, is growing. Power has been returned, to the lift.')
# --- a row of lamps going: the contactor, and the tubes ticking as they cool
for v in range(2):
    z=np.zeros(int(1.5*SR)); add(z,ring(.7,((62+4*v,.16,1.6),(121,.09,1.),(243,.05,.6),(702,.02,.45),(1890,.008,.4),(3300,.004,.3))),0); add(z,filt(N(.05),800,7000)*np.exp(-T(.05)/.006),0,.8)
    for _ in range(9): add(z,ring(.05,((R.uniform(2400,5200),.006,1.),)),R.uniform(.15,1.35),R.uniform(.02,.09))
    put('SW_F_LampOff_%02d'%(v+1),hall(z,2.6,.36,0),.9)
z=np.zeros(int(1.6*SR)); add(z,filt(N(.3),300,3000)*np.linspace(0,1,int(.3*SR))**2,0,.25); add(z,ring(1.1,((88,.22,1.6),(171,.12,1.2),(412,.07,.9),(977,.04,.6),(2210,.02,.4))),.29); add(z,filt(N(.09),900,9000)*np.exp(-T(.09)/.012),.29,1.); add(z,ring(.4,((143,.05,1.),(610,.03,.6))),.47,.6); put('SW_F_Breaker_01',hall(z,1.6,.24,0),.92)
# --- things that grow, moving: skin on skin, and a joint or two
for v in range(3):
    s=1.3; t=T(s); g=np.maximum(0,G(N(s),380)*17)**1.3; z=filt(N(s),500,4200)*g*.8+filt(N(s),160,900)*g*.7
    for _ in range(6): add(z,ring(.09,((R.uniform(700,1700),.008,1.),(R.uniform(2200,3800),.004,.6))),R.uniform(.05,1.1),R.uniform(.12,.4))
    put('SW_F_Rustle_%02d'%(v+1),hall(z*np.interp(t,[0,.15,.9,s],[0,1,.8,0]),.8,.16,0),.7)
for v in range(2):
    z=np.zeros(int(.9*SR))
    for at,f,g in ((.0,54,1.),(.17+.02*v,66,.72)): t=T(.3); add(z,np.sin(2*np.pi*(f*t+9*np.exp(-t/.03)*.03*f/9))*np.exp(-t/.075)*np.minimum(1,t/.008),at,g*1.6); add(z,filt(N(.16),90,700)*np.exp(-T(.16)/.03),at,g*.6); add(z,filt(N(.2),500,2500)*np.exp(-((T(.2)-.05)/.03)**2),at,g*.10)
    put('SW_F_Heart_%02d'%(v+1),hall(z,.7,.16,0),.92)
# --- the line: a chain over a wheel, a hook with weight on it
for v in range(2):
    z=np.zeros(int(1.4*SR))
    for i in range(7): f=R.uniform(.92,1.08); add(z,ring(.3,((1180*f,.03,.7),(2470*f,.02,.6),(3920*f,.014,.5),(410*f,.04,.5))),.06+.16*i+R.uniform(-.03,.03),R.uniform(.25,.9))
    s=T(1.2); add(z,np.sin(2*np.pi*(310*s+18*np.sin(2*np.pi*2.1*s)))*np.exp(-((s-.6)/.3)**2)*filt(np.abs(N(1.2)),None,40),.1,.5); put('SW_F_Chain_%02d'%(v+1),hall(z,1.4,.28,0),.72)
# --- nitrogen, and gas
for v in range(2):
    t=T(1.7); e=np.interp(t,[0,.08,1.2,1.7],[0,1,.9,0]); z=filt(N(1.7),1500,14000)*e+.5*filt(N(1.7),300,1200)*e*(1+.4*np.sin(2*np.pi*23*t)); put('SW_F_Cold_%02d'%(v+1),hall(z,.8,.12,0),.6)
    z=filt(N(1.7),40,420)*e*(1.2+G(N(1.7),700)*16)*2.2+filt(N(1.7),600,3800)*np.maximum(0,G(N(1.7),260)*13)*e; put('SW_F_Fire_%02d'%(v+1),hall(z,.7,.10,0),.72)
z=np.zeros(int(1.8*SR)); 
for i in range(60): at=1.5*(i/60)**.6; add(z,ring(.06,((R.uniform(1800,7600),.006,1.),(R.uniform(900,1600),.009,.5))),at,R.uniform(.2,.8)*(1-at/1.8)); 
add(z,ring(1.2,((236,.10,.8),(1410,.25,.25),(2230,.22,.2),(3790,.18,.15))),1.05,.9); put('SW_F_Freeze_01',hall(z,1.,.18,0),.75)
# --- a nose, working
for v in range(2):
    z=np.zeros(int(1.9*SR)); at=.05
    for i in range(4+v): d=R.uniform(.11,.17); t=T(d); add(z,(filt(N(d),900,5200)+.7*filt(N(d),250,900))*np.sin(np.pi*t/d)**.7*(1+.5*np.sin(2*np.pi*70*t)),at,R.uniform(.6,1.)); at+=d+R.uniform(.05,.11)
    d=.6; t=T(d); add(z,filt(N(d),350,2600)*np.sin(np.pi*t/d)*(1+.4*np.sin(2*np.pi*41*t)),at+.1,.55); put('SW_F_Sniff_%02d'%(v+1),hall(z,.7,.14,0),.7)
# --- the redcap: pleased with himself
for v in range(2):
    z=np.zeros(int(2.6*SR)); at=0
    for i in range(8+2*v): a=talk('heh','en-gb+m4',(205 if v else 188)*(1.09-.028*i),.85,-.08,.42,170,40+i+9*v,1.16); e=np.where(np.abs(a)>.03)[0]; a=a[e[0]:e[-1]][:int(.17*SR)]; a=a*(1+.7*np.sin(2*np.pi*47*np.arange(len(a))/SR))*np.interp(np.linspace(0,1,len(a)),[0,.1,.6,1],[0,1,.7,0]); add(z,filt(a,170,6000),at,1-.05*i); at+=.145+.012*i
    put('SW_F_Redcap_%02d'%(v+1),hall(z[:int((at+.2)*SR)],1.2,.2,0),.8)
# --- a bleat with nothing but air behind it: a reed at the end of a lung
for v in range(3):
    d=(1.15,.9,1.4)[v]; t=T(d); f0=(318,352,290)[v]*(1+.05*np.sin(np.pi*t/d)-.10*(t/d)**3); trem=.5+.5*np.tanh(3*np.sin(2*np.pi*(8.4+v)*t)); ph=2*np.pi*np.cumsum(f0*(1+.012*np.sin(2*np.pi*(8.4+v)*t)))/SR
    s=sum(np.sin(k*ph)/k**.85 for k in range(1,22)); s=filt(s,500,1500)*1.3+filt(s,2200,3600)*.8+.3*filt(s,None,700); env=np.interp(t,[0,.07,d*.7,d],[0,1,.8,0]); z=s*env*(.35+.65*trem)+filt(N(d),900,6500)*env*.55; w=T(.5); out=np.zeros(len(z)+int(.6*SR)); add(out,z,0); add(out,filt(N(.5),500,3200)*np.exp(-((w-.2)/.12)**2),d-.05,.35)
    put('SW_F_Bleat_%02d'%(v+1),hall(out,1.3,.22,0),.8)
for v in range(3): z=np.zeros(int(.35*SR)); add(z,ring(.2,((190+25*v,.022,1.),(640,.010,.7),(1500,.005,.6),(3100,.003,.4))),0); add(z,filt(N(.03),800,6000)*np.exp(-T(.03)/.004),0,.5); put('SW_F_Hoof_%02d'%(v+1),hall(z,.6,.16,0),.7)
# --- the tree: forty people asleep, and the wood they're in
for v in range(2):
    d=5.2; t=T(d); z=np.zeros(len(t))
    for i in range(9):
        f=(52,57,66,71,78,88,99,104,117)[i]*(1.0+.06*v); ph=2*np.pi*np.cumsum(f*(1+.02*np.sin(2*np.pi*R.uniform(.2,.7)*t+i)+.05*np.sin(np.pi*t/d)))/SR; s=sum(np.sin(k*ph+R.uniform(0,6))/k**1.1 for k in range(1,16)); c=R.uniform(330,620); s=filt(s,c*.75,c*1.3)+.5*filt(s,None,220)
        z+=s*np.exp(-((t-R.uniform(1.6,3.2))/R.uniform(1.0,1.7))**2)*R.uniform(.5,1.)
    cr=np.zeros(len(t)); at=.3
    while at<4.6: add(cr,ring(.12,((R.uniform(160,330),.025,1.),(R.uniform(600,1300),.012,.7))),at,R.uniform(.2,1.)); at+=R.uniform(.02,.22)
    put('SW_F_Tree_%02d'%(v+1),hall(z/np.abs(z).max()+.35*cr/np.abs(cr).max(),3.2,.34,0),.9)
