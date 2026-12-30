"""What a fight sounds like when nothing's landed yet. Tools/fight_sounds.py [outdir]    (the voices and the tools are the lockdown's)"""
import sys,numpy as np
OUT=(sys.argv+['/home/claude/mp5/Assets/Audio/'])[1]; sys.argv=['x',OUT]
_l=open('/home/claude/mp5/Tools/lockdown_people/sounds.py').read(); exec(_l.split("sys.argv=['x'")[0]); sys.argv=['x',OUT]
exec(_l[_l.index("_s=open("):_l.index('# ---------------------------------------------------------------- him, on everything')]); R=np.random.default_rng(91)
def grit(s,n,lo,hi,dec): 
    z=np.zeros(int(s*SR)); [add(z,filt(N(.02),lo,hi)*np.exp(-T(.02)/dec),R.uniform(0,max(.01,s-.03)),R.uniform(.2,1.)**2) for _ in range(n)]; return z
# a shoe that isn't being picked up: rubber, and what's under it
for v in range(4):
    s=.46+.07*v; e=env(s,((0,0),(.12,1),(.55,.75+.1*(v%2)),(1,0))); z=filt(N(s),180,1400)*e*.8+filt(N(s),1400,5200)*e*.28+.75*grit(s,46,900,7000,.0025)*e
    z+=.30*np.sin(phase(np.interp(T(s),[0,s*.5,s],[142+9*v,118,96])*(1+.05*G(N(s),260)*16)))*np.maximum(0,G(N(s),300)*15)*e; add(z,filt(N(.05),90,900)*np.exp(-T(.05)/.010),0.,.7); put('SW_Foot_Drag_%02d'%(v+1),hall(z,1.,.13,0),.62)
# the flat of a hand going along a floor
for v in range(3):
    s=.23; e=env(s,((0,0),(.3,1),(1,0))); z=filt(N(s),500,3300)*e*.5+.6*grit(s,18,1500,9000,.0016)*e; [add(z,filt(N(.012),1800,8000)*np.exp(-T(.012)/.002),q,.5) for q in R.uniform(.02,.2,3)]; put('SW_Hand_Slide_%02d'%(v+1),hall(z,.7,.09,0),.45)
# somebody being polite
def vis2(name,texts,w):
    for v,t in enumerate(texts): put('SW_L_Vis_%s_%02d'%(name,v+1),hall(talk(t,'en-gb+f2' if w else 'en-gb+m1',196 if w else 106,1.22,.05,.3,120,70+v,1.),1.2,.2,0),.82)
vis2('ShakeW',("How do you do.","Give us your hand, then."),True); vis2('ShakeM',("Put it there.","Pleased to meet you, at last."),False)
