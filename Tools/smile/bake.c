#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define N 4096
typedef float f; static f cl(f x,f a,f b){return x<a?a:x>b?b:x;} static f sm(f a,f b,f x){f t=cl((x-a)/(b-a),0,1);return t*t*(3-2*t);} static f mx(f a,f b,f t){return a+(b-a)*t;}
static uint32_t h3(int x,int y,int z){uint32_t h=x*374761393u+y*668265263u+z*2147483647u*3u+z*1274126177u;h=(h^(h>>13))*1274126177u;return h^(h>>16);} static f r3(int x,int y,int z){return h3(x,y,z)*(1.f/4294967296.f);}
static f vn(f x,f y,f z){int i=floorf(x),j=floorf(y),k=floorf(z);f u=x-i,v=y-j,w=z-k;u=u*u*(3-2*u);v=v*v*(3-2*v);w=w*w*(3-2*w);
#define R(a,b,c) r3(i+a,j+b,k+c)
return mx(mx(mx(R(0,0,0),R(1,0,0),u),mx(R(0,1,0),R(1,1,0),u),v),mx(mx(R(0,0,1),R(1,0,1),u),mx(R(0,1,1),R(1,1,1),u),v),w);}
static f fb(const f*p,f s,int o,f q){f a=.5,t=0,n=0;for(int i=0;i<o;i++){t+=a*vn(p[0]*s+q+i*17,p[1]*s+q*2,p[2]*s-q);n+=a;a*=.5;s*=2.03f;}return t/n;}
static f wor(const f*p,f s){f x=p[0]*s,y=p[1]*s,z=p[2]*s;int i=floorf(x),j=floorf(y),k=floorf(z);f d=9;for(int a=-1;a<2;a++)for(int b=-1;b<2;b++)for(int c=-1;c<2;c++){f u=i+a+r3(i+a,j+b,k+c)-x,v=j+b+r3(i+a+91,j+b,k+c)-y,w=k+c+r3(i+a,j+b+57,k+c)-z,e=u*u+v*v+w*w;if(e<d)d=e;}return sqrtf(d);}
static f lin(uint8_t c){f x=c/255.f;return x<.04045f?x/12.92f:powf((x+.055f)/1.055f,2.4f);} static uint8_t srgb(f x){x=cl(x,0,1);x=x<.0031308f?x*12.92f:1.055f*powf(x,1/2.4f)-.055f;return (uint8_t)(x*255+.5f);}
void raster(const f*T,int n,f*P){ // P: N*N*4, w=1 where covered
 for(int t=0;t<n;t++){const f*q=T+t*15;f x[3],y[3];for(int i=0;i<3;i++){x[i]=q[i*2]*N-.5f;y[i]=(1-q[i*2+1])*N-.5f;}f A=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0]);if(fabsf(A)<1e-9f)continue;
 int x0=floorf(fminf(x[0],fminf(x[1],x[2]))-1),x1=ceilf(fmaxf(x[0],fmaxf(x[1],x[2]))+1),y0=floorf(fminf(y[0],fminf(y[1],y[2]))-1),y1=ceilf(fmaxf(y[0],fmaxf(y[1],y[2]))+1);if(x0<0)x0=0;if(y0<0)y0=0;if(x1>N-1)x1=N-1;if(y1>N-1)y1=N-1;
 for(int j=y0;j<=y1;j++)for(int i=x0;i<=x1;i++){f b=((i-x[0])*(y[2]-y[0])-(x[2]-x[0])*(j-y[0]))/A,c=((x[1]-x[0])*(j-y[0])-(i-x[0])*(y[1]-y[0]))/A,a=1-b-c;f e=-.0008f;int in=a>=e&&b>=e&&c>=e;f*o=P+4*((long)j*N+i);f m=fminf(a,fminf(b,c));if(!in&&(m<-.9f||o[3]>=1))continue;a=cl(a,0,1);b=cl(b,0,1);c=cl(c,0,1);f s=a+b+c;a/=s;b/=s;c/=s;if(!in&&o[3]>.4f)continue;for(int k=0;k<3;k++)o[k]=a*q[6+k]+b*q[9+k]+c*q[12+k];o[3]=in?1:.5f;}}}
static f seg(const f*p,const f*a,const f*b,f*t){f d=0,l=0;for(int k=0;k<3;k++){d+=(p[k]-a[k])*(b[k]-a[k]);l+=(b[k]-a[k])*(b[k]-a[k]);}*t=cl(d/l,0,1);f e=0;for(int k=0;k<3;k++){f q=p[k]-a[k]-*t*(b[k]-a[k]);e+=q*q;}return sqrtf(e);}
static void nrm(const f*H,const uint8_t*src,uint8_t*dst,const f*P,f keep){
#pragma omp parallel for
 for(int j=0;j<N;j++)for(int i=0;i<N;i++){long o=(long)j*N+i;int l=i?i-1:i,r=i<N-1?i+1:i,u=j?j-1:j,d=j<N-1?j+1:j;f hx=0,hy=0;if(P[4*o+3]>0&&P[4*((long)j*N+l)+3]>0&&P[4*((long)j*N+r)+3]>0&&P[4*((long)u*N+i)+3]>0&&P[4*((long)d*N+i)+3]>0){hx=H[(long)j*N+l]-H[(long)j*N+r];hy=H[(long)d*N+i]-H[(long)u*N+i];}
 f x=(src[3*o]/127.5f-1)*keep+hx,y=(src[3*o+1]/127.5f-1)*keep+hy;x=cl(x,-.9f,.9f);y=cl(y,-.9f,.9f);f z=sqrtf(fmaxf(1-x*x-y*y,.05f)),L=1/sqrtf(x*x+y*y+z*z);dst[3*o]=(x*L*.5f+.5f)*255+.5f;dst[3*o+1]=(y*L*.5f+.5f)*255+.5f;dst[3*o+2]=(z*L*.5f+.5f)*255+.5f;}}
void skin(const f*P,const uint8_t*bc,const uint8_t*nm,const uint8_t*orm,const f*mouth,int nmz,const f*ey,uint8_t*obc,uint8_t*on,uint8_t*oorm){f*H=calloc((long)N*N,4);
#pragma omp parallel for schedule(dynamic,64)
 for(int j=0;j<N;j++)for(int i=0;i<N;i++){long o=(long)j*N+i;const f*p=P+4*o;f c[3];for(int k=0;k<3;k++)c[k]=lin(bc[3*o+k]);if(p[3]<=0){for(int k=0;k<3;k++)obc[3*o+k]=srgb(.55f-.12f*k);oorm[3*o]=255;oorm[3*o+1]=110;oorm[3*o+2]=0;continue;}
 f ax=fabsf(p[0]);f md=1;for(int m=0;m<nmz;m++){f d=0;for(int k=0;k<3;k++)d+=(p[k]-mouth[3*m+k])*(p[k]-mouth[3*m+k]);if(d<md)md=d;}md=sqrtf(md);
 f ex=ax-ey[0],ez=p[2]-ey[2];f eye=sm(1.25f,.85f,sqrtf(ex*ex/(.030f*.030f)+ez*ez/(.021f*.021f)))*(p[1]<-.045f);f brow=(p[1]<-.06f)*sm(.0f,.004f,ax-.008f)*sm(.064f,.058f,ax)*sm(.015f,.018f,ez)*sm(.052f,.046f,ez);f lip=sm(.0125f,.0085f,md);f keep=fmaxf(eye,fmaxf(brow*.45f,lip));
 f wh=.80f,y=(c[0]+c[1]+c[2])/3;f shade=cl(y/wh,.80f,1.06f);f blush=.34f*sm(.026f,.006f,sqrtf((ax-.040f)*(ax-.040f)+(p[2]-1.548f)*(p[2]-1.548f)))*(p[1]<-.03f)+.30f*sm(.016f,.004f,sqrtf(p[0]*p[0]+(p[2]-1.546f)*(p[2]-1.546f)))*(p[1]<-.10f)+.35f*sm(.066f,.076f,ax)*(p[1]>-.06f)*sm(1.53f,1.545f,p[2])*sm(1.61f,1.59f,p[2])+.45f*sm(.022f,.008f,md)*(1-lip);
 f m1=fb(p,38,5,3),m2=fb(p,170,4,9),m3=fb(p,620,3,1);blush=cl(blush*(.55f+.9f*m2)+.22f*sm(.52f,.75f,m2)*.6f,0,1);f base[3]={.800f,.790f,.785f},red[3]={.690f,.640f,.650f},vein[3]={.60f,.62f,.67f},v[3];f vv=1-sm(.0f,.045f,fabsf(fb(p,26,4,40)-.5f));vv*=.20f*sm(.45f,.7f,m1)*(sm(1.50f,1.47f,p[2])+sm(.045f,.065f,ax)*(p[2]>1.57f)+eye*.6f);
 f mot=.94f+.11f*m1+.08f*(m2-.5f)+.05f*(m3-.5f);f po=wor(p,900);f pore=sm(.42f,.12f,po)*(.35f+.65f*sm(.05f,.01f,ax)+.3f*blush);
 for(int k=0;k<3;k++){f b=mx(base[k],red[k],blush);b=mx(b,vein[k],vv);b*=mot*(1-.10f*pore);f feat=b*cl(c[k]/wh,0,1.05f);v[k]=mx(b*shade,feat,keep);}
 f fr=fb(p,310,2,70);if(!(keep>.3f)&&fr>.80f){f a=sm(.80f,.86f,fr)*.0f;v[0]=mx(v[0],.6f,a);}
 for(int k=0;k<3;k++)obc[3*o+k]=srgb(v[k]);f ro=.47f-.10f*sm(.03f,.0f,ax)*(p[1]<-.08f)+.12f*(m2-.5f)+.06f*pore;ro=mx(ro,.30f,lip);ro=mx(ro,.55f,eye*sm(.35f,.1f,y));oorm[3*o]=orm[3*o];oorm[3*o+1]=cl(ro,.1f,1)*255;oorm[3*o+2]=0;
 H[o]=(-.30f*pore+.16f*fb(p,1500,2,5)+.30f*fb(p,420,3,8))*(1-.4f*lip)*(1-.5f*eye);}
 nrm(H,nm,on,P,.55f);free(H);}
void suit(const f*P,const uint8_t*bc,const uint8_t*nm,const uint8_t*orm,const uint8_t*lite,const f*J,uint8_t*obc,uint8_t*on,uint8_t*oorm){ // J: hand_l, middle_01_l, then 3 darts a,b (left)
 f*H=calloc((long)N*N,4);f ax[3],L=0;for(int k=0;k<3;k++){ax[k]=J[3+k]-J[k];L+=ax[k]*ax[k];}L=sqrtf(L);for(int k=0;k<3;k++)ax[k]/=L;
#pragma omp parallel for schedule(dynamic,64)
 for(int j=0;j<N;j++)for(int i=0;i<N;i++){long o=(long)j*N+i;const f*p=P+4*o;f c[3];for(int k=0;k<3;k++)c[k]=lin(bc[3*o+k]);f v[3],ro,h=0;oorm[3*o]=orm[3*o];oorm[3*o+2]=0;if(p[3]<=0){for(int k=0;k<3;k++)obc[3*o+k]=srgb(c[k]*.4f);oorm[3*o+1]=210;continue;}
 f q[3]={fabsf(p[0]),p[1],p[2]};f t=0;for(int k=0;k<3;k++)t+=(q[k]-J[k])*ax[k];f y=(c[0]+c[1]+c[2])/3;int red=c[0]>.12f&&c[0]>3*c[1]+.02f;f m1=fb(p,22,5,3),m2=fb(p,240,3,9);
 f w1=sinf((p[0]+p[2])*5200),w2=sinf((p[0]-p[2])*5200+p[1]*3000);
 if(q[0]>.385f&&t>.004f){ // white cotton gloves, three rows of stitching on the back
  f a=.0f;h=.10f*w1*w2+.55f*fb(p,900,2,3);f cr=0;for(int d=0;d<3;d++){f s;f e=seg(q,J+6+6*d,J+9+6*d,&s);if(q[1]>J[1]-.006f){f u=(s>0&&s<1)?1:.0f;f g=sm(.0021f,.0003f,e)*u;f st=.5f+.5f*sinf(s*150);a=fmaxf(a,g*(.55f+.45f*st));cr+=sm(.0055f,.0018f,e)*u*1.6f-g*3.2f;}}h+=cr;f d=.92f+.12f*m1-.07f*sm(.55f,.8f,m2)-.42f*a;f fold=cl(.55f+.45f*y/.75f,.6f,1.03f);v[0]=.70f*d*fold;v[1]=.685f*d*fold;v[2]=.65f*d*fold;ro=.86f;}
 else if(p[2]<.222f){ if(red){v[0]=.36f*(.85f+.3f*m1);v[1]=.004f;v[2]=.006f;ro=.24f;} else if(y<.085f){v[0]=v[1]=v[2]=.0075f;ro=.11f+.10f*sm(.5f,.8f,m1);h=.05f*m2;} else {f k=.72f+.35f*m1;v[0]=.105f*k;v[1]=.070f*k;v[2]=.066f*k;ro=.52f;h=.25f*w1*w2;} }
 else { int light=lite[o]>127&&!red; f tie=(q[0]<.034f&&p[1]<-.045f&&p[2]>1.075f&&p[2]<1.455f&&!light);
  if(light){f d=(.90f+.10f*m1)*cl(.45f+.55f*y/.72f,.5f,1.04f);v[0]=.70f*d;v[1]=.70f*d;v[2]=.69f*d;ro=.78f;h=.10f*w1*w2;}
  else if(tie){f d=.75f+.5f*cl(y/.03f,.2f,1.6f)*.5f;f tw=.5f+.5f*sinf((p[0]*.8f+p[2])*2600);v[0]=.0135f*d;v[1]=.0130f*d;v[2]=.0150f*d;ro=.36f+.12f*tw;h=.22f*tw;}
  else {f d=.62f+.38f*cl(red?1.f:y/.028f,.25f,1.9f);f tw=.5f+.5f*sinf((p[0]+p[2]*1.0f+p[1]*.6f)*4200);d*=.90f+.20f*m2+.05f*tw;v[0]=.0165f*d;v[1]=.0165f*d;v[2]=.0185f*d;f li=sm(.80f,.90f,fb(p,1400,1,33));for(int k=0;k<3;k++)v[k]+=.006f*li;ro=.84f-.05f*m1;h=.13f*tw+.30f*fb(p,1100,2,4);} }
 for(int k=0;k<3;k++)obc[3*o+k]=srgb(v[k]);oorm[3*o+1]=cl(ro,.05f,1)*255;H[o]=h;}
 nrm(H,nm,on,P,1.f);free(H);}
