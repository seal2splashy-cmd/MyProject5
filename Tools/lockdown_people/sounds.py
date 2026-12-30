"""lockdown: its door, its phones, its tannoy, and who's here. Tools/lockdown_people/sounds.py [outdir]"""
import sys,numpy as np
sys.argv=['x',(sys.argv+['/home/claude/voice/l/'])[1]]
_s=open('/home/claude/mp5/Tools/archive_people/sounds.py').read(); exec(_s.split("sys.argv=['x'")[0]); exec(open('/home/claude/mp5/Tools/smile/voice_smooth.py').read().split("def line(")[0])
exec(_s[_s.index('R=np.random'):_s.index('# ---------------------------------------------------------------- the building')]); R=np.random.default_rng(57)
def plus(*q): n=max(map(len,q)); return sum(np.r_[a,np.zeros(n-len(a))] for a in q)
def metal(sec,f0,n,d=.3,sp=1.7): return ring(sec,[(f0*(1+k*sp*(1+.07*R.uniform(-1,1))),d/(1+.45*k),1./(1+.4*k)) for k in range(n)])
def horn(x,w=.42,s=2.8): x=filt(x,420,3300,4); x=np.tanh(2.2*x/np.abs(x).max()); return hall(filt(x,420,3600,4)+.012*filt(R.standard_normal(len(x)),500,3000),s,w,0)
# ---------------------------------------------------------------- him, on everything
def ann(name,text,f0=98): a=talk(text,'en-gb+m1',f0,1.10,-.04,.16,130,4,1.); z=np.zeros(int(.35*SR)+len(a)+int(.25*SR)); add(z,filt(N(.05),700,4000)*np.exp(-T(.05)/.008),.02,.8); t=T(.22); add(z,np.sin(2*np.pi*1180*t)*np.exp(-t/.09)*.25,.05); add(z,a,.35,1.); put('SW_L_Say_%s_01'%name,horn(z),.82)
for n,t in (('Power','Power, to the lock. Thank you. Whoever that was.'),('Order','Order received. Two keys. Two people.'),('Dark','Lights out.'),('Light','Lights.'),('Rain','Sprinklers. Nobody can hear a thing, in this.'),('Guns','Guns on. They fire at what moves. Try not to be behind it.'),('NoGuns','Guns off.'),('Open','The lock is opening. Four minutes. It has been a pleasure, keeping you.'),('Three','Three minutes.'),('Two','Two minutes.'),('One','One minute. Mind the gap.'),('Done','The lock is open. Goodbye.')): ann(n,t)
for n,t in (('road','It is on the main road.'),('exchange','It is in the exchange.'),('control','It is in control.'),('quarantine','It is in quarantine.'),('barracks','It is in the barracks.'),('numbers','It is in the numbers room.'),('turbine','It is in the turbine hall.'),('lock','It is at the lock.')): ann('In_'+n,t)
for v in range(2):
    s=3.4; t=T(s); f=63+3*v; z=sum(g*np.sin(phase(np.full(len(t),f*h)*(1+.006*G(N(s),900)*30))) for h,g in ((1,1.),(2,.7),(3,.35),(5,.18)))*env(s,((0,0),(.2,1),(.75,.8),(1,0))); put('SW_L_AnnHum_%02d'%(v+1),hall(np.tanh(1.6*z)+.12*filt(N(s),300,3000)*env(s,((0,0),(.3,.6),(1,0))),2.4,.34,0),.6)
    s=1.9; z=throat(s,196-10*v,118,((560,1.4),(1180,1.3),(2300,1.),(3100,.6)),.9,.8,((0,0),(.03,1),(.5,.9),(1,0)),.03); z=np.tanh(5*z/np.abs(z).max()); t=T(s); z+=.35*np.sin(phase(2100+500*np.sin(2*np.pi*3*t)))*env(s,((0,0),(.05,1),(.6,.8),(1,0))); put('SW_L_AnnShout_%02d'%(v+1),hall(filt(z,300,4200),4.,.5,0),.99)
s=1.3; put('SW_L_AnnBreath_01',horn(filt(N(s),300,3800)*env(s,((0,0),(.7,1),(.96,1),(1,0))),.3,1.6),.85)
s=.7; put('SW_L_AnnSwing_01',hall(filt(N(s),120,1500)*env(s,((0,0),(.45,.3),(.6,1),(.75,.3),(1,0)))+.5*throat(s,120,88,((400,1.),(900,.8)),.8,.6),1.,.18,0),.8)
z=np.zeros(int(4.6*SR)); [add(z,throat(1.2,90+22*k,70+18*k,((480,1.),(1050,1.),(2200,.6)),.8,.6,((0,0),(.1,1),(.6,.8),(1,0)))*.7,.1+.16*k) for k in range(6)]; add(z,np.sin(phase(np.interp(T(3.6),[0,.5,3.6],[300,2400,1500])*(1+.03*G(N(3.6),300)*20)))*env(3.6,((0,0),(.2,1),(.7,.8),(1,0))),.6,.7); put('SW_L_AnnRises_01',horn(z/np.abs(z).max(),.5,3.6),.98)
z=np.zeros(int(4.*SR)); add(z,throat(1.8,140,52,((520,1.2),(1100,1.),(2100,.6)),.95,.7,((0,0),(.05,1),(.6,.7),(1,0))),.05); add(z,filt(N(2.),500,4000)*np.maximum(0,G(N(2.),200)*14)**1.5*env(2.,((0,1),(1,0))),1.3,.6); add(z,ring(.8,((52,.2,3.),(90,.1,1.5))),1.75,1.); put('SW_L_AnnDies_01',horn(z,.4,3.4),.95)
# ---------------------------------------------------------------- the numbers: windpipes, and something working them
W='Nought|One|Two|Three|Four|Five|Six|Seven|Eight|Nine'.split('|')
def pipe(x): x=x/np.abs(x).max(); f=.55*x+1.1*filt(x,250,700)+.7*filt(x,1000,1900); n=len(f); return hall(np.tanh(1.5*f*(1+.25*np.sin(2*np.pi*31*np.arange(n)/SR)))+.05*filt(R.standard_normal(n),200,1500),.7,.14,0)
for k,w in enumerate(W): put('SW_L_Num_%d_01'%k,pipe(talk(w+'.','en-gb+f5',150,1.05,-.10,.45,130,9+k,.92)),.8)
put('SW_L_Num_Lock_01',pipe(talk('The lock.','en-gb+f5',142,1.2,-.12,.45,120,3,.92)),.8); s=1.7; put('SW_L_Num_Breath_01',pipe(filt(N(s),200,2400)*env(s,((0,0),(.5,1),(.58,.1),(.7,.8),(1,0)))),.55)
# ---------------------------------------------------------------- the phones. It's you. You'll want to do these yourself
s=1.9; t=T(s); r_=(np.sin(2*np.pi*1040*t)+.8*np.sin(2*np.pi*1310*t)+.4*np.sin(2*np.pi*2650*t))*(np.sin(2*np.pi*20*t)>0)*(((t<.42)|((t>.68)&(t<1.10)))*1.); put('SW_L_Ring_01',hall(filt(r_,500,7000)+.4*r_*filt(N(s),1500,5000),1.4,.24,0),.85)
z=np.zeros(int(.4*SR)); add(z,metal(.2,1700,5,.02)*.5+filt(N(.2),500,6000)*np.exp(-T(.2)/.01),.02); add(z,filt(N(.1),300,3000)*np.exp(-T(.1)/.02),.13,.6); put('SW_L_PickUp_01',z,.7); t=T(3.); put('SW_L_Tone_01',filt((np.sin(2*np.pi*350*t)+np.sin(2*np.pi*440*t))*env(3.,((0,0),(.02,1),(.9,1),(1,0))),300,3400),.4)
def line_(x): x=filt(x,340,3000,4); return np.tanh(2.6*x/np.abs(x).max())+.05*filt(R.standard_normal(len(x)),600,3000)
for n,L in (('Shutter',("Hello? It's me. Listen. It was the shutter, by the armoury.","It had been waiting for somebody. I walked, straight under it.","Stand by it. Let it come down. Then go.")),('Lamp',("Don't talk, there isn't time. The light. Outside Control.","I stopped, underneath it, to listen.","Don't stop there. Whatever you hear.")),('Switch',("The big switch. It spits. And then it's quiet. And then it spits.","I didn't count."))):
    z=np.zeros(int(13.2*SR)); [add(z,talk(t_,'en-gb+m3',118,1.12,-.05,.42,132,21+k,1.),.5+4.2*k,.9) for k,t_ in enumerate(L)]
    if n=='Switch': add(z,metal(.2,1700,5,.02)+filt(N(.2),500,6000)*np.exp(-T(.2)/.01),8.6,.7); t=T(3.2); add(z,(np.sin(2*np.pi*350*t)+np.sin(2*np.pi*440*t))*.3,9.2)
    put('SW_L_Call_%s_01'%n,line_(z[:int((13.0 if n!='Switch' else 12.4)*SR)]),.75)
# ---------------------------------------------------------------- the building
for v in range(2):
    s=1.1; z=np.zeros(int(s*SR)); [add(z,metal(.12,430+60*R.uniform(-1,1),6,.03)*R.uniform(.5,1.)+filt(N(.12),900,7000)*np.exp(-T(.12)/.008)*.6,k*.052+R.uniform(0,.01),.8) for k in range(19)]; z+=.25*np.sin(phase(np.full(len(z),96+5*v)))+.2*filt(N(s),60,300); put('SW_L_Shutter_%02d'%(v+1),hall(z,2.4,.34,0),.85)
    z=np.zeros(int(3.4*SR)); add(z,ring(2.8,((29+3*v,.6,3.),(47,.45,2.4),(83,.3,1.4),(151,.16,.8))),.02); add(z,filt(N(1.6),60,3500)*np.exp(-T(1.6)/.22),.02,2.); [add(z,plus(filt(N(.2),200,5000)*np.exp(-T(.2)/.03),.4*metal(.2,R.uniform(300,1200),4,.04)),R.uniform(.1,2.2),R.uniform(.15,.7)) for _ in range(26)]; put('SW_L_Fall_%02d'%(v+1),hall(np.tanh(z*.8),4.,.5,0),.99)
    s=.5; z=np.zeros(int(s*SR)); [add(z,filt(N(.05),700,14000)*np.exp(-T(.05)/.006),R.uniform(0,.38),R.uniform(.4,1.)) for _ in range(24)]; z+=.5*np.sign(np.sin(2*np.pi*100*T(s)))*env(s,((0,1),(.6,.8),(1,0)))*np.abs(filt(N(s),20,200)); put('SW_L_Zap_%02d'%(v+1),hall(z,1.4,.22,0),.9)
    s=.55; z=np.zeros(int(.8*SR)); add(z,plus(filt(N(.09),200,6000)*np.exp(-T(.09)/.010),ring(.3,((240+30*v,.03,1.5),(610,.02,1.)))),.02); [add(z,filt(N(.02),900,9000)*np.exp(-T(.02)/.003),R.uniform(.03,.2),R.uniform(.3,.8)) for _ in range(12)]; put('SW_L_Plank_%02d'%(v+1),hall(z,1.2,.2,0),.9)
    s=.7; z=np.sin(phase(np.interp(T(s),[0,.3,s],[1900+300*v,2300,1700])*(1+.03*G(N(s),200)*16)))*np.maximum(0,G(N(s),90)*9)*env(s,((0,0),(.2,1),(1,0))); put('SW_L_Squeak_%02d'%(v+1),hall(z,2.,.3,0),.45)
    s=2.1; put('SW_L_Rain_%02d'%(v+1),hall((filt(N(s),900,9000)*.6+filt(N(s),200,900)*.5)*env(s,((0,0),(.15,1),(.85,1),(1,0))),1.,.2,0),.5)
for v in range(3):
    z=np.zeros(int(1.2*SR)); at=.02
    for k in range(3): add(z,ring(.25,((190+20*v,.03,1.6),(420,.02,1.),(2100+90*k,.02,.7),(3900,.012,.4)))+filt(N(.25),600,9000)*np.exp(-T(.25)/.006),at,.7+.15*k); at+=.27+.02*v
    put('SW_L_Hammer_%02d'%(v+1),hall(z,1.6,.24,0),.9); put('SW_L_Clang_%02d'%(v+1),hall(metal(.6,520+70*v,8,.12)+filt(N(.6),1200,9000)*np.exp(-T(.6)/.012),1.6,.24,0),.85)
    s=.5; z=filt(N(s),60,9000)*np.exp(-T(s)/.018)*2+ring(s,((78+4*v,.05,2.5),(160,.03,1.3)))+.4*metal(s,1400,5,.03); put('SW_L_Sentry_%02d'%(v+1),hall(np.tanh(1.8*z),2.4,.3,0),.98)
    z=np.zeros(int(1.5*SR)); at=.03; [add(z,ring(.2,((128+6*v,.035,1.7),(262,.02,1.),(540,.012,.5))),at+q) for q in ((0,.26,.52),(0,.2,.62,.82),(0,.55))[v]]; put('SW_L_Knock_%02d'%(v+1),hall(z,1.,.16,0),.85)
    z=ring(.3,((66+5*v,.04,1.6),(124,.025,1.)))+filt(N(.3),150,1900)*np.exp(-T(.3)/.03)*.9; put('SW_L_BareStep_%02d'%(v+1),hall(z,1.5,.24,0),.8); z=np.zeros(int(.4*SR)); [add(z,ring(.2,((96+8*v,.025,1.),(240,.014,.7)))+filt(N(.2),300,3500)*np.exp(-T(.2)/.012)*.8,.012*k,R.uniform(.5,1.)) for k in range(5)]; put('SW_L_HandStep_%02d'%(v+1),hall(z,1.5,.24,0),.8)
z=np.zeros(int(2.4*SR)); t=T(1.0); [add(z,(np.sign(np.sin(2*np.pi*f*t))*.4+np.sin(2*np.pi*f*t))*env(1.,((0,0),(.03,1),(.9,1),(1,0))),q) for f,q in ((392,.02),(311,1.12))]; put('SW_L_Alarm_01',hall(filt(z,250,3500),4.,.5,0),.7)
z=np.zeros(int(.8*SR)); add(z,metal(.7,900,9,.10)+filt(N(.7),700,12000)*np.exp(-T(.7)/.012)*1.6,.01); put('SW_L_Snap_01',hall(z,2.,.32,0),.95)
s=1.2; put('SW_L_Creak_01',hall(np.sin(phase(np.interp(T(s),[0,.6,s],[180,260,150])*(1+.05*G(N(s),260)*18)))*np.maximum(0,G(N(s),300)*18)**1.3+.3*filt(N(s),100,900)*np.maximum(0,G(N(s),300)*14),2.6,.36,0),.8)
s=8.5; f=np.interp(T(s),[0,6.5,s],[14,49,50]); z=.9*np.sin(phase(f))+.6*np.sin(phase(f*2.02))+.35*np.sin(phase(f*6))+.22*np.sin(phase(f*13.1)); put('SW_L_Turbine_01',hall((np.tanh(z)+.5*filt(N(s),120,1600)*np.linspace(.1,1,int(s*SR)))*env(s,((0,0),(.3,.6),(.8,1),(1,0))),3.4,.4,0),.85)
s=10.; f=np.interp(T(s),[0,1,9,s],[20,46,47,20]); z=np.tanh(1.8*np.sin(phase(f)))+.4*np.sin(phase(f*7.03))+.35*filt(N(s),150,1200); [add(z,metal(.4,260,6,.1)*1.2,q) for q in np.arange(.6,9,1.15)]; put('SW_L_Hoist_01',hall(z*env(s,((0,0),(.08,1),(.92,1),(1,0))),4.,.45,0),.9)
# ---------------------------------------------------------------- a nice day: five birds on a tape that's been round a few times
def wow(x): n=len(x); i=np.arange(n)+SR*.0016*np.cumsum(G(R.standard_normal(n),4000)*60)/SR*30+SR*.0011*np.sin(2*np.pi*.9*np.arange(n)/SR); return np.interp(np.clip(i,0,n-1),np.arange(n),x)
B=([(0,.09,4200,5200),(.13,.09,4300,5300),(.26,.22,5200,3500)],[(k*.085,.06,3300+260*(k%3),3900) for k in range(12)],[(0,.32,2600,2350),(.40,.32,2150,2050)],[(0,.05,5400,6000),(.09,.05,5600,6200),(.18,.05,5400,6000),(.36,.30,4100,4700)],[(k*.21,.13,2900+500*(k%2),3300-300*(k%2)) for k in range(6)])
for v,b in enumerate(B):
    z=np.zeros(int((b[-1][0]+b[-1][1]+.5)*SR)); [add(z,np.sin(phase(np.linspace(f0,f1,int(d*SR))*(1+.02*np.sin(2*np.pi*38*T(d)))))*env(d,((0,0),(.15,1),(.8,.7),(1,0))),at+.05) for at,d,f0,f1 in b]; put('SW_L_Bird_%02d'%(v+1),hall(filt(wow(z),700,6000)+.010*filt(R.standard_normal(len(z)),800,6000),1.1,.2,0),.6)
z=np.zeros(int(1.1*SR)); add(z,filt(N(.03),600,5000)*np.exp(-T(.03)/.005),.05,1.4); add(z,np.sin(phase(np.interp(T(.5),[0,.2,.5],[900,240,880])))*env(.5,((0,0),(.2,1),(1,0))),.12,.4); add(z,filt(N(.6),1000,6000)*env(.6,((0,0),(.3,.4),(1,0))),.2,.25); put('SW_L_TapeJoin_01',hall(z,.8,.14,0),.55); s=1.; put('SW_L_Brush_01',hall(filt(N(s),1200,7000)*env(s,((0,0),(.08,1),(.4,.2),(.5,.9),(.85,.3),(1,0))),1.2,.2,0),.6)
# ---------------------------------------------------------------- the Wardens: breath in a bucket
def visor(x): return hall(sum(g*filt(x,f*.8,f*1.25) for f,g in ((240,1.),(690,1.4),(1500,1.),(2900,.5))),.35,.22,0)
for v in range(3):
    s=2.; put('SW_L_WardenBreath_%02d'%(v+1),visor(filt(N(s),200,3500)*env(s,((0,0),(.2,.8),(.4,.08),(.52,.08),(.75,1),(1,0)))+.15*throat(s,82,74,((400,1.),(900,.5)),.5,.3,((0,0),(.5,0),(.75,.7),(1,0)))),.6)
    a=talk(("It's here.","Moving.","Say again?")[v],'en-gb+m4',104,.95,-.05,.2,150,61+v,.94); z=np.zeros(len(a)+int(.5*SR)); add(z,filt(N(.06),1200,5000)*np.exp(-T(.06)/.02),.0); add(z,np.tanh(4*filt(a,500,2600,4)/np.abs(filt(a,500,2600,4)).max()),.1,.9); add(z,filt(N(.12),1200,5000)*np.exp(-T(.12)/.05),len(a)/SR+.15,.8); put('SW_L_Radio_%02d'%(v+1),hall(z,.8,.12,0),.65)
for v in range(2): put('SW_L_WardenSees_%02d'%(v+1),visor(np.tanh(3*throat(.62,150+18*v,118,((520,1.3),(1150,1.2),(2400,.7)),.7,.5,((0,0),(.05,1),(.6,.8),(1,0))))),.95)
put('SW_L_WardenDies_01',visor(throat(1.9,120,58,((420,1.2),(950,.9),(2100,.4)),.8,.7,((0,0),(.05,1),(.5,.5),(1,0)))),.85)
# ---------------------------------------------------------------- the Omen
for v in range(2):
    z=np.zeros(int(2.4*SR)); [add(z,filt(N(.26),70,1500)*env(.26,((0,0),(.3,1),(1,0)))+.35*filt(N(.26),1500,8000)*env(.26,((0,0),(.35,1),(1,0))),.05+k*(.29+.015*v),1-.08*k) for k in range(7)]; put('SW_L_Wings_%02d'%(v+1),hall(z,2.8,.36,0),.85)
z=np.zeros(int(1.4*SR)); add(z,ring(.6,((62,.09,2.),(118,.06,1.2),(340,.03,.6))),.02); add(z,metal(.8,210,6,.2)*.6,.05); [add(z,filt(N(.03),1500,9000)*np.exp(-T(.03)/.004),R.uniform(.2,.9),R.uniform(.2,.5)) for _ in range(9)]; put('SW_L_Perch_01',hall(z,2.8,.36,0),.75)
s=2.6; n=int(s*SR); z=0
for d,g in ((1,1.),(1.19,.7),(1.50,.4)): f=np.interp(np.linspace(0,1,n),[0,.15,.6,1],[620*d,980*d,900*d,480*d])*(1+.05*np.sin(2*np.pi*27*T(s))); p=phase(f); z=z+g*(np.sin(p)+.5*np.sin(2*p)+.3*np.sin(3*p))
put('SW_L_OmenCry_01',hall((np.tanh(z)+.5*filt(N(s),900,6000))*env(s,((0,0),(.06,1),(.6,.8),(1,0))),4.6,.55,0),.95)
# ---------------------------------------------------------------- Zero: more than one of him, not quite together
def crowd(s,f,k,form,shape,seed=0): 
    z=np.zeros(int((s+.6)*SR)); [add(z,throat(s*R.uniform(.8,1.),f*q*R.uniform(.96,1.04),f*q*.85,[(a*R.uniform(.9,1.1),g) for a,g in form],.7,.45,shape),R.uniform(0,.35),1/(1+.3*i)) for i,q in enumerate((1,1.26,.8,1.6,.66,2.05)[:k])]; return z
for v in range(3): put('SW_L_Zero_%02d'%(v+1),hall(crowd(2.2+.3*v,78+5*v,4,((420,1.2),(860,1.),(1900,.4)),((0,0),(.3,1),(.7,.7),(1,0))),2.,.28,0),.85)
put('SW_L_ZeroDies_01',hall(np.tanh(1.4*crowd(4.2,96,6,((480,1.2),(1040,1.1),(2300,.5)),((0,0),(.1,1),(.5,.8),(1,0)))),3.4,.42,0),.95)
for v in range(3): put('SW_L_Behind_%02d'%(v+1),hall(np.tanh(1.3*crowd(1.7+.3*v,104+8*v,6,((520,1.3),(1000,1.1),(2300,.6)),((0,0),(.12,1),(.55,.7),(1,0))))+.0,3.,.4,0),.9)
for v in range(2): put('SW_L_BehindReach_%02d'%(v+1),hall(crowd(.9,150+14*v,4,((600,1.2),(1250,1.1),(2500,.7)),((0,0),(.5,.6),(.85,1),(1,0))),2.,.3,0),.9)
put('SW_L_BehindRoar_01',hall(np.tanh(2*crowd(3.4,92,6,((560,1.4),(1120,1.3),(2300,.9),(3200,.5)),((0,0),(.12,1),(.7,.95),(1,0)))),5.,.55,0),.99); put('SW_L_BehindDies_01',hall(crowd(4.4,120,6,((480,1.2),(960,1.),(2000,.4)),((0,0),(.1,1),(.35,.7),(1,0))),4.,.48,0),.92)
# ---------------------------------------------------------------- the Lookers, and the ones at the door
for v in range(3): s=1.8; put('SW_L_Sigh_%02d'%(v+1),hall(filt(N(s),260,2600)*env(s,((0,0),(.35,.8),(.45,.2),(.6,1),(1,0)))+.12*throat(s,118,100,((500,1.),(1000,.6)),.2,.5,((0,0),(.5,0),(.65,1),(1,0))),1.8,.26,0),.45)
put('SW_L_Lookers_01',hall(plus(crowd(2.8,160,6,((640,1.2),(1150,1.2),(2600,.8)),((0,0),(.5,.4),(.8,1),(1,0))),.3*filt(N(3.4),600,5000)*env(3.4,((0,0),(.7,1),(1,0)))),3.,.42,0),.95)
VW=["Hello? It's only me. It's ever so cold, out here.","I've brought your tea up. Open the door, there's a love.","I looked after you. All those times. You could, open a door.","I can hear you breathing, poppet."]; VM=["Evening. Sorry to trouble you. Might we come in?","We won't stop long.","It's about the arm you lost. We've got it here.","They'll open it, if we ask them. We'd rather it was you."]
def door(x): return hall(filt(x,120,2400)+.25*x,.9,.16,0)
def vis(name,text,w,shift=1.):
    for v in range(2): put('SW_L_Vis_%s_%02d'%(name,v+1),door(talk(text,'en-gb+f2' if w else 'en-gb+m1',192 if w else 108,1.2,.04,.3,122,40+v,shift)),.75)
[vis('W%d'%(k+1),t,True) for k,t in enumerate(VW)]; [vis('M%d'%(k+1),t,False) for k,t in enumerate(VM)]; vis('Wait',"That's all right. We'll wait.",True)
for v in range(2): a=talk('Oh, thank you.','en-gb+f2',196,1.25,.05,.3,118,50+v,1.); b=talk('Oh, thank you.','en-gb+m1',108,1.25,.05,.3,118,60+v,1.); a,b=fit(a,b); put('SW_L_Vis_Thanks_%02d'%(v+1),hall(a+.8*b,1.,.16,0),.8)
s=1.5; put('SW_L_VisTurn_01',hall(np.tanh(3*throat(s,130,420,((700,1.2),(1500,1.2),(2900,.9)),.8,.6,((0,0),(.3,.3),(.6,1),(1,0)),.04))+.4*filt(N(s),500,6000)*np.maximum(0,G(N(s),150)*12),2.4,.34,0),.96)
