/* husk_skin.c - what's wrong with a husk's skin, per texel, from its place on the body (cm). Built and run by bake_husk_skin.py. */
#include <math.h>
#include <stdint.h>
static inline float cl(float x){return x<0?0:x>1?1:x;}
static inline float ss(float a,float b,float x){float t=cl((x-a)/(b-a));return t*t*(3-2*t);}
static inline float mixf(float a,float b,float t){return a+(b-a)*t;}
static inline uint32_t hs(int x,int y,int z,uint32_t s){uint32_t h=(uint32_t)x*73856093u^(uint32_t)y*19349663u^(uint32_t)z*83492791u^s*2654435761u;h=(h^(h>>13))*1274126177u;h^=h>>16;h*=2246822519u;return h^(h>>15);}
#define F01(h) ((float)((h)&0xffffff)/16777215.f)
static float vn(float x,float y,float z,uint32_t s){
  float fx=floorf(x),fy=floorf(y),fz=floorf(z);int i=fx,j=fy,k=fz;x-=fx;y-=fy;z-=fz;x=x*x*(3-2*x);y=y*y*(3-2*y);z=z*z*(3-2*z);
  float a[8];for(int q=0;q<8;q++)a[q]=F01(hs(i+(q&1),j+(q>>1&1),k+(q>>2),s));
  return mixf(mixf(mixf(a[0],a[1],x),mixf(a[2],a[3],x),y),mixf(mixf(a[4],a[5],x),mixf(a[6],a[7],x),y),z);}
static float fbm(const float*p,float f,int o,uint32_t s){float v=0,a=1,n=0;for(int i=0;i<o;i++){v+=a*vn(p[0]*f,p[1]*f,p[2]*f,s+i);n+=a;a*=.5f;f*=2.03f;}return v/n;}
/* distance (cm) to the nearest wall between cells: a branching net */
static float net(const float*p,float cell,float jit,uint32_t s){
  float q[3]={p[0]/cell,p[1]/cell,p[2]/cell};int c[3]={floorf(q[0]),floorf(q[1]),floorf(q[2])};float P[27][3],D[27];int best=0;float bd=1e9;
  for(int n=0;n<27;n++){int x=c[0]+n%3-1,y=c[1]+n/3%3-1,z=c[2]+n/9-1;uint32_t h=hs(x,y,z,s),h2=hs(y,z,x,s+77),h3=hs(z,x,y,s+191);
    P[n][0]=x+.5f+jit*(F01(h)-.5f);P[n][1]=y+.5f+jit*(F01(h2)-.5f);P[n][2]=z+.5f+jit*(F01(h3)-.5f);
    float a=P[n][0]-q[0],b=P[n][1]-q[1],d=P[n][2]-q[2];D[n]=a*a+b*b+d*d;if(D[n]<bd){bd=D[n];best=n;}}
  float e=1e9;for(int n=0;n<27;n++)if(n!=best){float a=P[n][0]-P[best][0],b=P[n][1]-P[best][1],d=P[n][2]-P[best][2];float l=sqrtf(a*a+b*b+d*d);float w=(D[n]-bd)/(2*l);if(w<e)e=w;}
  return e*cell;}
static void mx(float*c,float a,float r,float g,float b){a=cl(a);c[0]=mixf(c[0],r,a);c[1]=mixf(c[1],g,a);c[2]=mixf(c[2],b,a);}
/* pos,nrm cm; col linear in/out; height mm out; rough out (add) */
void husk(long n,const float*P,const float*N,float*C,float*H,float*R,int ns,const float*S){
  for(long i=0;i<n;i++){const float*p=P+3*i,*m=N+3*i;float*c=C+3*i;float h=0,r=0;
    const float keep=1.f;float ax=fabsf(p[0]);
    if(p[2]>143.f){                                          /* the face: eyes gone back into the skull, hollow cheeks */
      float a=ax-3.17f,b=p[1]-9.5f,d=p[2]-160.9f;float e=sqrtf(a*a+b*b+d*d*1.35f)+1.3f*(fbm(p,.7f,3,171)-.5f);
      mx(c,ss(3.7f,1.7f,e)*.72f,c[0]*.36f,c[1]*.25f,c[2]*.36f);
      a=ax-5.3f;b=p[1]-7.6f;d=p[2]-155.4f;mx(c,expf(-(a*a+b*b+d*d)/6.5f)*.45f,c[0]*.58f,c[1]*.52f,c[2]*.56f);}
    float w[3]={p[0]+2.6f*(fbm(p,.16f,3,3)-.5f)*2,p[1]+2.6f*(fbm(p,.16f,3,13)-.5f)*2,p[2]+2.6f*(fbm(p,.16f,3,23)-.5f)*2};
    float big=fbm(p,.055f,3,41),mid=fbm(p,.21f,4,51),fine=fbm(p,2.1f,4,61),grain=fbm(p,9.f,2,71);
    /* mottling: a loose lace of colour under a thin skin */
    float lace=net(w,2.3f,.95f,5);float la=ss(.62f,.05f,lace)*ss(.38f,.62f,mid)*.34f;
    mx(c,la*keep,c[0]*.62f,c[1]*.42f,c[2]*.62f);
    /* blood that has settled: the back, the undersides of the arms, the backs of the legs */
    float low=ss(.15f,-.75f,m[1])*ss(.36f,.60f,big*.55f+mid*.45f);float press=ss(.62f,.72f,fbm(p,.10f,2,81));
    mx(c,low*(1-press*.8f)*.62f*keep,c[0]*.52f,c[1]*.27f,c[2]*.40f);
    /* green over the belly, spreading up the flanks */
    float belly=expf(-(powf((p[0]-6.f)/13.f,2)+powf((p[2]-101.f)/13.f,2)))*ss(-4.f,4.f,p[1])*ss(.25f,.6f,mid*.6f+big*.4f);
    mx(c,belly*.62f*keep,c[0]*.46f,c[1]*.80f,c[2]*.62f);
    /* the big veins showing through, dark and branching */
    float wh=ss(.44f,.60f,fbm(p,.075f,3,91)+.10f*expf(-powf((p[2]-122.f)/14.f,2))+.06f*ss(22.f,34.f,ax));
    float n1=net(w,6.4f,1.f,7),n2=net(w,3.1f,1.f,9);
    float wd=.10f+.10f*fbm(p,.3f,2,95);
    float v1=expf(-powf(n1/(wd*1.5f),2)),v2=expf(-powf(n2/(wd*.8f),2))*ss(2.6f,.3f,n1)*.75f;float halo=expf(-powf(n1/.62f,2))*.30f;
    float up=ss(141.f,147.f,p[2]);if(up>0){                  /* finer on the head: the temples, the scalp, the sides of the neck */
      float a=ax-6.6f,b=p[1]-3.5f,d=p[2]-164.f;float n3=net(w,2.5f,1.f,17);float th=fmaxf(expf(-(a*a+b*b+d*d)/26.f),fmaxf(ss(.50f,.66f,fbm(p,.16f,3,181)),ss(150.f,146.f,p[2])*.8f));
      v2=fmaxf(v2,expf(-powf(n3/.085f,2))*th*up*.9f);wh=fmaxf(wh,up*th);wh*=1-.8f*up*ss(5.f,2.5f,sqrtf(p[0]*p[0]+(p[1]-11.f)*(p[1]-11.f)*.5f+(p[2]-154.f)*(p[2]-154.f)));}
    float v=fmaxf(v1,v2)*wh*keep;mx(c,halo*wh*keep,c[0]*.62f,c[1]*.66f,c[2]*.86f);mx(c,v*.72f,.038f,.030f,.042f);
    h+=.34f*fmaxf(expf(-powf(n1/(wd*2.4f),2)),.6f*expf(-powf(n2/(wd*1.5f),2))*ss(2.6f,.3f,n1))*wh*keep;
    /* bruises */
    float br=ss(.60f,.74f,fbm(p,.13f,3,101)+.10f*(fine-.5f));mx(c,br*.55f*keep,c[0]*.44f,c[1]*.34f,c[2]*.62f);
    float hal=ss(.53f,.60f,fbm(p,.13f,3,101))*(1-br);mx(c,hal*.25f*keep,c[0]*.95f,c[1]*1.02f,c[2]*.55f);
    /* skin going to parchment: dry, cracked, yellow */
    float dry=ss(.60f,.72f,fbm(p,.095f,3,111));float crack=ss(.045f,.0f,net(w,.62f,1.f,15))*dry;
    mx(c,dry*.40f*keep,c[0]*.92f,c[1]*.86f,c[2]*.60f);mx(c,crack*.55f*keep,c[0]*.40f,c[1]*.28f,c[2]*.26f);h-=.16f*crack*keep;r+=.10f*dry*keep;
    /* sores: x y z radius(cm) seed depth */
    for(int k=0;k<ns;k++){const float*s=S+6*k;float a=p[0]-s[0],b=p[1]-s[1],d=p[2]-s[2];float q=a*a+b*b+d*d;if(q>s[3]*s[3]*7.f)continue;
      float o[3]={p[0]+s[4]*3.7f,p[1],p[2]};float t=sqrtf(q)/s[3]+(fbm(o,1.1f/s[3],4,121)-.5f)*1.05f;
      float rim=ss(2.1f,.95f,t),op=ss(1.02f,.90f,t),in=ss(.86f,.45f,t);
      mx(c,rim*.50f,c[0]*.62f,c[1]*.26f,c[2]*.24f);
      mx(c,op,.115f*(.6f+.8f*fine),.014f*(.5f+fine),.011f*(.5f+fine));
      if(s[5]>.5f){float slough=ss(.46f,.60f,fbm(o,3.2f,3,131));mx(c,in*slough*.8f,.235f,.165f,.060f);}
      float cr=op*ss(.52f,.62f,fbm(o,2.4f,3,141))*(s[5]>.5f?.7f:1.f);mx(c,cr*.92f,.020f,.0065f,.005f);
      h+=.55f*ss(1.5f,1.02f,t)*(1-op)*s[3]-(1.5f*op*s[3]*.7f)*(.75f+.5f*fine)+.8f*cr*fine*s[3];
      r+=op*(1-cr)*-.32f+cr*.12f;}
    /* pores and dead flakes */
    float g=1+(.20f*(grain-.5f)+.16f*(fine-.5f))*keep;c[0]*=g;c[1]*=g;c[2]*=g;h+=(.05f*(fine-.5f)+.03f*(grain-.5f))*keep;
    H[i]=h;R[i]=r+.05f*(fine-.5f)*keep;}}
/* triangles in UV space -> place and normal per texel */
void raster(int R,int n,const float*uv,const float*P,const float*N,float*OP,float*ON){
  for(int t=0;t<n;t++){float x[3],y[3];for(int k=0;k<3;k++){x[k]=uv[6*t+2*k]*R-.5f;y[k]=(1-uv[6*t+2*k+1])*R-.5f;}
    float d=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0]);if(fabsf(d)<1e-9f)continue;
    int x0=fmaxf(0,floorf(fminf(x[0],fminf(x[1],x[2])))),x1=fminf(R-1,ceilf(fmaxf(x[0],fmaxf(x[1],x[2])))),y0=fmaxf(0,floorf(fminf(y[0],fminf(y[1],y[2])))),y1=fminf(R-1,ceilf(fmaxf(y[0],fmaxf(y[1],y[2]))));
    for(int j=y0;j<=y1;j++)for(int i=x0;i<=x1;i++){float b=((i-x[0])*(y[2]-y[0])-(x[2]-x[0])*(j-y[0]))/d,c=((x[1]-x[0])*(j-y[0])-(i-x[0])*(y[1]-y[0]))/d,a=1-b-c;
      if(a<-.02f||b<-.02f||c<-.02f)continue;long o=3L*(j*(long)R+i);for(int k=0;k<3;k++){OP[o+k]=a*P[9*t+k]+b*P[9*t+3+k]+c*P[9*t+6+k];ON[o+k]=a*N[9*t+k]+b*N[9*t+3+k]+c*N[9*t+6+k];}}}}
