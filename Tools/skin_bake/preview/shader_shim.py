"""runs the wounds() + filth() HLSL out of Tools/body_parts_ue59.py on the raster of the body, in C++"""
import re,sys,subprocess,types,numpy as np,cv2
src=open('/home/claude/mp5/Tools/body_parts_ue59.py').read()
got={}
class Any:
    def __getattr__(s,k): return Any()
    def __call__(s,*a,**k): return Any()
u=Any(); u.LinearColor=lambda *a:None
def grab(fn):
    codes=[]
    def code(t,ins,n=3): codes.append((t,list(ins),n)); return ('C',len(codes)-1)
    ns={'u':u}; i=src.index('def %s('%fn); j=src.index('\ndef ',i+5); exec(src[i:j],ns); return ns,codes,code
nw,cw,code=grab('wounds'); nw['wounds'](Any(),code,'P','F'); W=cw[-1][0]
nf,cf,code2=grab('filth'); nf['wounds']=lambda *a:'W'; nf['wrapped']=lambda *a:'N'; nf['filth'](Any(),code2,lambda *a,**k:'N',lambda *a:None)
cf=[c for c in cf if 'atan2' not in c[0]]; M,D,ALL,RGH=[c[0] for c in cf][:4]
fix=lambda t:t.replace('[branch] ','').replace('\\n','\n')
cpp='''#include <cmath>
#include <algorithm>
struct float2{float x,y;float2(float a,float b):x(a),y(b){}};
struct float3{float x,y,z;};
struct float4{union{struct{float x,y,z,w;};struct{float r,g,b,a;};struct{float3 xyz;float w_;};struct{float3 rgb;float a_;};};float4(){}float4(float A,float B,float C,float D):x(A),y(B),z(C),w(D){}};
#define O(o) inline float3 operator o(float3 a,float3 b){return float3(a.x o b.x,a.y o b.y,a.z o b.z);} inline float3 operator o(float3 a,float b){return float3(a.x o b,a.y o b,a.z o b);} inline float3 operator o(float b,float3 a){return float3(b o a.x,b o a.y,b o a.z);}
O(+)O(-)O(*)O(/)
typedef float F1;
inline float max(double a,double b){return a>b?a:b;}inline float min(double a,double b){return a<b?a:b;}inline float saturate(float x){return max(0,min(1,x));}inline float clamp(float x,float a,float b){return max(a,min(b,x));}
inline float smoothstep(double a,double b,double x){float t=saturate((x-a)/(b-a));return t*t*(3-2*t);}inline float lerp(double a,double b,double t){return a+(b-a)*t;}inline float3 lerp(float3 a,float3 b,float t){return a+(b-a)*t;}
inline float step(double a,double x){return x>=a;}inline float frac(double x){return x-floor(x);}inline float dot(float3 a,float3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}struct float2_{};inline float2 operator*(float2 a,float b){return float2(a.x*b,a.y*b);}inline float2 operator-(float2 a,float2 b){return float2(a.x-b.x,a.y-b.y);}inline float2 operator+(float2 a,float2 b){return float2(a.x+b.x,a.y+b.y);}inline float2 operator-(float a,float2 b){return float2(a-b.x,a-b.y);}inline float2 operator*(float2 a,float2 b){return float2(a.x*b.x,a.y*b.y);}inline float2 operator*(float a,float2 b){return b*a;}inline float2 floor(float2 a){return float2(std::floor(a.x),std::floor(a.y));}inline float dot(float2 a,float2 b){return a.x*b.x+a.y*b.y;}inline float length(float2 a){return sqrt(a.x*a.x+a.y*a.y);}
inline float3 cross(float3 a,float3 b){return float3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);}
#define abs(x) fabsf(x)
#define float3(...) float3{__VA_ARGS__}
'''.replace('#define float3(...) float3{__VA_ARGS__}\n','')
cpp+='static float4 fw(float3 P,float4 F,const float4*Q){'+''.join('const float4&%s%d=Q[%d];'%(c,i,i*4+k) for i in range(8) for k,c in enumerate('ABCD'))+fix(W)+'}\n'
cpp+='static float3 fm(float3 P,float4 A,float4 B,float4 F,float4 R){'+fix(M)+'}\nstatic float3 fd(float4 A,float4 F){'+fix(D)+'}\nstatic float4 fa(float3 M,float3 D,float4 W,float4 F,float Amount){'+fix(ALL)+'}\n'
cpp+='''extern "C" void go(long n,const float*P,const float*N4,const float*Q,float amt,float*o){for(long i=0;i<n;i++){float3 p(P[3*i],P[3*i+1],P[3*i+2]);const float4*S=(const float4*)(N4+16*i);
 float4 w=fw(p,S[2],(const float4*)Q);float3 m=fm(p,S[0],S[1],S[2],S[3]),d=fd(S[0],S[2]);float4 c=fa(m,d,w,S[2],amt);o[4*i]=c.x;o[4*i+1]=c.y;o[4*i+2]=c.z;o[4*i+3]=c.w;}}'''
cpp=re.sub(r'(?<![\w.])(\d*\.\d+|\d+\.)(?![\w.])',r'\1f',cpp)
open('w.cpp','w').write(cpp); r=subprocess.run(['g++','-O2','-ffast-math','-std=c++20','-fpermissive','-w','-shared','-fPIC','w.cpp','-o','w.so'],capture_output=True,text=True); 
if r.returncode: print(r.stderr[:3000]); sys.exit(1)
import ctypes; L=ctypes.CDLL('./w.so'); f=np.ctypeslib.ndpointer(np.float32,flags='C'); L.go.argtypes=[ctypes.c_long,f,f,f,ctypes.c_float,f]
NO=cv2.imread('/home/claude/mp5/Assets/Textures/Hospital/T_AH_GrimeNoise.png',-1).astype(np.float32)/255; NO=NO[...,[2,1,0,3]] if NO.shape[2]==4 else np.dstack([NO[...,::-1],NO[...,0]])
def samp(P,s,o=(0,0)):
    h=NO.shape[0]; ss=lambda a,b,q:(lambda t:t*t*(3-2*t))(np.clip((q-a)/(b-a),0,1)); arm=ss(17,21,np.abs(P[:,0]))*ss(80,88,P[:,2]); U=(np.arctan2(P[:,0],P[:,1]+2)*12*(1-arm)+(P[:,0]+(P[:,1]-P[:,2])*.45)*arm)*s[0]+o[0]; V=(-P[:,2]+P[:,1]*.5*arm)*s[1]+o[1]; x=(U%1*h).astype(np.float32); y=(V%1*h).astype(np.float32); big=cv2.copyMakeBorder(NO,0,2,0,2,cv2.BORDER_WRAP); k=len(x)//4096+1; pad=k*4096-len(x)
    return cv2.remap(big,np.pad(x,(0,pad)).reshape(k,4096),np.pad(y,(0,pad)).reshape(k,4096),cv2.INTER_LINEAR).reshape(-1,4)[:len(P)]
def wound(p,n,along,size,width,run=0,torn=.3,wet=1,seed=3.):
    p,n,a=[np.array(x,float) for x in (p,n,along)]; n/=np.linalg.norm(n); a-=n*(a@n); a/=np.linalg.norm(a); g=np.array([0,0,-1.]); ang=np.arctan2(g@np.cross(n,a),g@a); return [*p,size,*a,width,*n,ang,run,wet,seed,torn]
def apply(P,ws,amt=1.):
    P=np.ascontiguousarray(P,np.float32); Q=np.zeros((8,16),np.float32)
    for i,w in enumerate(ws): Q[i]=w
    N=np.ascontiguousarray(np.stack([samp(P,(.021,.021)),samp(P,(.0075,.0075),(.4,.2)),samp(P,(.17,.17)),samp(P,(.046,.0055),(.2,.3))],1).reshape(-1,16),np.float32); o=np.empty((len(P),4),np.float32); L.go(len(P),P,N,np.ascontiguousarray(Q),amt,o); return o
