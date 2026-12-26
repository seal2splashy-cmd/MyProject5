import sys; sys.path.insert(0,'/home/claude/ui')
from flesh import *
# three strips of living tissue on transparent: health = muscle, stamina = nerve, hunger = stomach lining. L = how full
W,Hh=12.,4.5; h,w=540,1440; X,Y=np.meshgrid(np.linspace(-6,6,w),np.linspace(2.25,-2.25,h)); f=lambda s,o,sd: fbm(h,w,s,o,.5,sd)
H=np.zeros((h,w))-1; col=np.zeros((h,w,3)); mask=np.zeros((h,w),bool); rough=np.full((h,w),.25); wet=np.full((h,w),.6); glow=np.zeros((h,w,3))
def strip(cy,r0,x0,x1,L,kind,sd):
    wob=.05*f(200,2,sd)+cy; u=(X-x0)/(x1-x0); r=r0*(1+.10*f(90,3,sd+1)[h//2][None,:])*np.clip(np.minimum(u,1-u)*14,0,1)**.45; off=(Y-wob); d=np.abs(off); inside=(d<r)&(u>0)&(u<1)
    t=np.sqrt(np.clip(1-(d/np.maximum(r,1e-3))**2,0,1)); edge=L+.018*f(26,3,sd+2)+.02*np.sin(off/r0*9); dead=np.clip((u-edge)/.02,0,1)
    if kind=='muscle':
        fib=np.sin(off/r0*15+1.5*f(150,2,sd+3)); hh=.42*t*(1+.09*fib); c=np.stack([.44+.12*fib,.035+.02*fib,.03+.012*fib],-1); te=np.clip((.05-u)/.03,0,1)[...,None]; c=c*(1-te)+np.array([.6,.5,.4])*te
    elif kind=='nerve':
        b=np.abs(np.sin(u*52)); hh=.26*t*(.85+.2*b); c=np.array([.66,.50,.27])*(.8+.2*b)[...,None]; c=np.where((b<.18)[...,None],np.array([.30,.10,.07]),c)
    else:
        b=np.abs(np.sin(u*34+.9*f(80,2,sd+3))); hh=.30*t*(.78+.3*b); c=np.array([.52,.22,.15])*(.7+.4*b)[...,None]; v=ridges(h,w,46,sd+4,14)[...,None]; c=c*(1-.6*v)+np.array([.26,.02,.05])*.6*v
    # the lost part dries out, shrinks and goes black, with the tear raw at the edge
    hh=hh*(1-.62*dead)+.05*dead*f(16,3,sd+6)*t; dc=np.array([.060,.036,.032])*(1+.35*f(20,3,sd+7))[...,None]; c=c*(1-dead[...,None])+dc*dead[...,None]
    raw=np.exp(-((u-edge)/.012)**2)[...,None]; c=c*(1-raw)+np.array([.55,.03,.02])*raw; hh+=.05*raw[...,0]
    H[inside]=hh[inside]; col[inside]=np.clip(c,0,1)[inside]; mask[inside]=True; rough[inside]=(.24*(1-dead)+.7*dead)[inside]; wet[inside]=(.6*(1-dead)+.03*dead)[inside]
strip(1.15,.62,-5.6,5.6,.66,'muscle',3); strip(-.25,.30,-5.6,2.6,.82,'nerve',23); strip(-1.35,.42,-5.6,1.2,.38,'gut',43)
render('/home/claude/ui/vit.png',H,col,mask,W,Hh,(1600,600),48,glow,rough,1.15,wet)
