// Arm ergonomics: what a hold asks of wrist, forearm roll and elbow. Same maths as AHErgo (OperatorArmsComponent.cpp).
// gcc -O3 -march=native -ffast-math -shared -fPIC ergo.c -o libergo.so -lm   then tune.py, tunepath.py, motion.py
#include <math.h>
typedef struct{double x,y,z;}V; static V v(double a,double b,double c){V r={a,b,c};return r;}
static V add(V a,V b){return v(a.x+b.x,a.y+b.y,a.z+b.z);} static V sub(V a,V b){return v(a.x-b.x,a.y-b.y,a.z-b.z);} static V mul(V a,double s){return v(a.x*s,a.y*s,a.z*s);}
static double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;} static V cr(V a,V b){return v(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);} static double len(V a){return sqrt(dot(a,a));} static V U(V a){double l=len(a);return l>1e-9?mul(a,1/l):a;}
static V rot(V ax,double t,V p){double c=cos(t),s=sin(t);return add(add(mul(p,c),mul(cr(ax,p),s)),mul(ax,dot(ax,p)*(1-c)));}
#define R2D 57.29577951308232
static const double L1=29.6,L2=26.4,PALM=9.6;
// out: roll flex dev up over elbow(3) wrist(3) fwd(3) palm(3) diag
double conf(int s,const double*g_,const double*ax_,const double*ed_,double lean,double phi,double th,double slip,double*out){
 V S=v(-7+lean,18*s,-21),g=v(g_[0],g_[1],g_[2]),ax=U(v(ax_[0],ax_[1],ax_[2])),ed=v(ed_[0],ed_[1],ed_[2]);
 V e=U(sub(ed,mul(ax,dot(ax,ed)))),sec=rot(ax,phi*s,e),o=mul(cr(ax,sec),s),palm=mul(o,-1),pole=v(-.2,.55*s,-1),fore=U(sub(g,S)),fwd=sec,w=g,E=S,p=pole;double diag=30,D=0;V side=U(cr(sec,ax));
 for(int i=0;i<4;i++){ if(i){double c=dot(fore,ax);c=c>1?1:c<-1?-1:c;diag=90-R2D*acos(c);diag=diag<14?14:diag>46?46:diag;}
  fwd=U(rot(side,diag/R2D,sec)); w=sub(add(add(g,mul(o,3.4)),mul(sec,.4)),mul(fwd,PALM)); V d=sub(w,S);D=len(d);double Dc=D<(L1+L2)*.98?D:(L1+L2)*.98;V u=mul(d,1/D);double al=(L1*L1-L2*L2+Dc*Dc)/(2*Dc),h=L1*L1-al*al;h=h>0?sqrt(h):0;
  V p0=U(sub(pole,mul(u,dot(pole,u)))),p1=mul(cr(u,p0),s);p=add(mul(p0,cos(th)),mul(p1,sin(th)));E=add(add(S,mul(u,al)),mul(p,h));w=add(S,mul(u,Dc));fore=U(sub(w,E)); }
 V hinge=mul(U(cr(U(sub(E,S)),fore)),s),c=cr(fwd,fore);double cn=len(c);V pm=palm,ix=U(sub(ax,mul(fwd,dot(ax,fwd)))); if(cn>1e-6){V a=mul(c,1/cn);double t=atan2(cn,dot(fwd,fore));pm=rot(a,t,palm);ix=rot(a,t,ix);}
 pm=U(sub(pm,mul(fore,dot(pm,fore))));V hp=U(sub(hinge,mul(fore,dot(hinge,fore))));double tw=R2D*atan2(dot(cr(hp,pm),fore),dot(hp,pm))*s;
 V id=cr(fore,pm);if(dot(ix,id)<0)id=mul(id,-1);double fl=R2D*atan2(dot(fwd,pm),dot(fwd,fore)),x=dot(fwd,id);x=x>1?1:x<-1?-1:x;double dv=R2D*asin(x);
 double over=D-(L1+L2)*.98,a=fabs(tw);
 double k=(tw/75)*(tw/75)+(a>80?(a-80)*(a-80)/144:0),f=fl/(fl>0?60:50),q=dv/(dv>0?18:32);k+=.8*(f*f+q*q);double ex=sqrt(f*f+q*q)-1;if(ex>0)k+=12*ex*ex;
 double ph=phi*R2D/slip,t6=th*R2D/60;k+=.5*ph*ph+.25*t6*t6;if(p.z>.3)k+=6.25*(p.z-.3)*(p.z-.3);if(over>0)k+=over*over/9;
 if(out){double r[]={tw,fl,dv,p.z,over,E.x,E.y,E.z,w.x,w.y,w.z,fwd.x,fwd.y,fwd.z,palm.x,palm.y,palm.z,diag};for(int i=0;i<18;i++)out[i]=r[i];}
 return k;}
double best(int s,const double*g,const double*ax,const double*ed,double lean,double slip,double*ph,double*th,int global,double*out){
 double b=1e18,P=*ph,T=*th,st=8/R2D;
 if(global){for(int i=-5;i<=5;i++)for(int j=-3;j<=6;j++){double p=i*20/R2D,t=j*20/R2D,k=conf(s,g,ax,ed,lean,p,t,slip,0);if(k<b){b=k;P=p;T=t;}}st=12/R2D;}else b=conf(s,g,ax,ed,lean,P,T,slip,0);
 for(int n=0;n<14&&st>.7/R2D;n++){int im=0;for(int d=0;d<4;d++){double p=P+(d==0)*st-(d==1)*st,t=T+(d==2)*st-(d==3)*st,k=conf(s,g,ax,ed,lean,p,t,slip,0);if(k<b-1e-9){b=k;P=p;T=t;im=1;}}if(!im)st*=.5;}
 *ph=P;*th=T;if(out)conf(s,g,ax,ed,lean,P,T,slip,out);return b;}
