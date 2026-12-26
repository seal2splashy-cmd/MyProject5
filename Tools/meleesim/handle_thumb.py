import sys; A_=sys.argv[1:]
from fist_solve import *
import grip3
from PIL import Image
def setup(radius,roll=32):
    S=grip3.solve_handle(radius,dict(pad=2.1,mcp_x=0.4,roll=roll)); b=S['bones']['r']; rp,Qh,W=b[('hand',0)]
    QS={d:[Qh.T@b[(d,j)][1] for j in range(3)] for d in G.DIG}
    c=Qh.T@(-W)+H; ax=Qh.T@np.array([0,0,1.])
    return QS,c,ax
def run(radius,maxit=35):
    QS0,c,ax=setup(radius); d_ax=lambda p: np.linalg.norm((p-c)-np.outer((p-c)@ax,ax),axis=1)-radius
    J=lambda d:[L.loc(q) for q in L.fk(d,QS0[d])]
    FING=part(*[(d,j) for d in ('index','middle','ring') for j in (0,1,2)])
    rest_pad=unit(np.cross(TH,unit(R.head['thumb'][2]-R.head['thumb'][1]))); padm=part(('thumb',2))&((N0@rest_pad)*SGN>0.45)
    M=L.fk('middle',QS0['middle']); mt=M[2]+QS0['middle'][2]@(R.head['middle'][2]-R.head['middle'][1])*0.4   # middle finger's last bone
    I=L.fk('index',QS0['index']); it=I[2]+QS0['index'][2]@(R.head['index'][2]-R.head['index'][1])*0.4
    def ev(v,full=False):
        QS=dict(QS0); QS['thumb']=thumb(*v); P=skin(QS); N=normals(P)*SGN
        gf=gap(P,N,padm,FING); gh=d_ax(P[padm]); near=np.minimum(gf,gh)
        T=part(('thumb',1),('thumb',2)); g2=gap(P,N,T,FING); h2=d_ax(P[T]); h0=d_ax(P[part(('thumb',0))])
        j=L.fk('thumb',QS['thumb']); tip=j[2]+QS['thumb'][2]@(R.head['thumb'][2]-R.head['thumb'][1])*0.95
        k=80*(np.sort(near)[:35].mean()+0.05)**2+40*np.sum(np.minimum(g2+0.2,0)**2)+40*np.sum(np.minimum(h2+0.15,0)**2)+4*np.sum(np.minimum(h0+0.35,0)**2)
        rad=lambda p:(p-c)-ax*((p-c)@ax); out=unit(rad((mt+it)/2))
        want=(mt*0.6+it*0.4)+out*1.5; k+=0.8*np.sum((tip-want)**2)
        soft=np.array([20,15,12,25,35]); wid=np.array([25,25,20,30,35]); k+=0.05*np.sum(((np.array(v)-soft)/wid)**2)
        return (k,np.sort(near)[:35].mean(),g2.min(),h2.min(),np.linalg.norm(tip-want)) if full else k
    best=None
    for s in range(2):
        r=differential_evolution(ev,[(-10,50),(-20,50),(-20,40),(0,60),(0,75)],maxiter=maxit,popsize=8,seed=s,polish=False); r=minimize(ev,r.x,method='Nelder-Mead',options=dict(maxiter=180,xatol=.2,fatol=1e-3))
        if best is None or r.fun<best.fun: best=r
    print('R',radius,best.x.round(1),'cost %.2f pad %.2f into fingers %.2f into handle %.2f tip off %.2f'%ev(best.x,True),flush=True)
    return QS0,c,ax,best.x
def pic(QS,c,ax,radius,tag):
    pts=skin(QS); up=ax; fw=unit(X-ax*(X@ax)); sd=np.cross(up,fw); M=np.stack([fw,-sd if False else sd,up],1); P=(pts-c)@M; ims=[]
    for n,cam in (('thumb side',[4,-30,8]),('palm',[-30,-10,8]),('front',[30,-8,6])):
        for sg in (1,):
            G.render({'h':(P,TR)},f'/tmp/ht.png',cam=cam,look=[0,0,3],lens=60,res=(460,400),handle=radius); ims.append(Image.open('/tmp/ht.png').convert('RGB'))
    return ims
if __name__=='__main__':
    rows=[]; out={}
    for radius in [float(a) for a in A_] or [1.25,1.56,1.9]:
        QS0,c,ax,v=run(radius); out[radius]=v.round(1).tolist()
        old=dict(QS0); a=pic(old,c,ax,radius,'old'); new=dict(QS0); new['thumb']=thumb(*v); rows.append(a+pic(new,c,ax,radius,'new'))
    json.dump(out,open('handle_thumbs.json','w'))
    W_=Image.new('RGB',(460*6,400*len(rows)))
    for r,row in enumerate(rows):
        for k,i in enumerate(row): W_.paste(i,(460*k,400*r))
    W_.resize((460*4,int(400*len(rows)*4/6))).save('handle_thumbs.jpg',quality=88)
