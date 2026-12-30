# Offline check of the operator fist (fingers + thumb) on the MetaHuman bind-pose skeleton exported by
# Saved/dev/claude_dump_body_mesh.py (operator_body_mesh.json). Mirrors UOperatorArmsComponent::SolveArm curl maths.
import json, numpy as np, math
B={k:np.array(v,float) for k,v in json.load(open('/mnt/user-data/uploads/MyProject5/Saved/Exports/operator_body_mesh.json'))['bones'].items()}
def unit(v): n=np.linalg.norm(v); return v/n if n>1e-9 else v
def rot(axis, ang):  # rotation matrix (right-hand rule, standard math = FQuat)
    a=unit(axis); c,s=math.cos(ang),math.sin(ang); x,y,z=a
    return np.array([[c+x*x*(1-c), x*y*(1-c)-z*s, x*z*(1-c)+y*s],[y*x*(1-c)+z*s, c+y*y*(1-c), y*z*(1-c)-x*s],[z*x*(1-c)-y*s, z*y*(1-c)+x*s, c+z*z*(1-c)]])
s='r'
H=B['hand_'+s]; Mid1=B['middle_01_'+s]
kd=unit(Mid1-H); pd=unit(B['pinky_01_'+s]-B['index_01_'+s]); chiral=unit(np.cross(kd,pd)); palmar=-chiral  # right
D={}
for d in ('index','middle','ring','pinky','thumb'):
    D[d]=[B[f'{d}_0{j}_{s}'] for j in (1,2,3)]
def digit_axis(d): return unit(np.cross(unit(D[d][1]-D[d][0]), palmar))
thumbdir=unit(D['thumb'][1]-D['thumb'][0]); toc=(H+0.6*(Mid1-H))-D['thumb'][0]; toc-=thumbdir*(toc@thumbdir); oppaxis=unit(np.cross(thumbdir,toc))
def pose(d, bends, opp=0.0):
    pts=[D[d][0].copy()]; cum=0
    segs=[D[d][1]-D[d][0], D[d][2]-D[d][1], 0.8*(D[d][2]-D[d][1])]
    for j in range(3):
        cum+=bends[j]; Q=rot(digit_axis(d),cum)
        if d=='thumb': Q=rot(oppaxis, opp) @ Q
        pts.append(pts[-1]+Q@segs[j])
    return np.array(pts)
def signed(F,T,ax):
    F=unit(F);T=unit(T); return math.atan2(np.cross(F,T)@ax, F@T)
rest={}
for d in ('index','middle','ring','pinky'):
    base=B[f'{d}_metacarpal_{s}'] if f'{d}_metacarpal_{s}' in B else H
    ax=digit_axis(d); s0=D[d][1]-D[d][0]; s1=D[d][2]-D[d][1]
    rest[d]=[signed(D[d][0]-base,s0,ax), signed(s0,s1,ax), 0.6*signed(s0,s1,ax)]
anat=np.radians([86,104,78]); curl=0.93
fist={d: pose(d,[anat[j]*curl-rest[d][j] for j in range(3)]) for d in rest}
# hand frame for reporting: x=knuckle dir, y=index->pinky, z=dorsal
X=kd; Y=pd - (pd@X)*X; Y=unit(Y); Z=np.cross(X,Y)
def loc(p): q=p-H; return np.array([q@X,q@Y,q@Z]).round(1)
print('dorsal sign check: Z . palmar =', round(Z@palmar,2))
for d in fist: print(d,'tip',loc(fist[d][-1]),'PIP',loc(fist[d][2]))
print('thumb rest', [loc(p) for p in pose('thumb',[0,0,0])])
jc=np.radians([55,70,45])
for curlv,opp in ((0.45*1,35),(0.95,58),(0.6,70),(1.0,45)):
    t=pose('thumb',[jc[j]*curlv for j in range(3)], math.radians(opp)*1.0)
    print(f'thumb curl {curlv} opp {opp}: tip', loc(t[-1]), 'IP', loc(t[2]))

# ---- search: thumb lying across the middle phalanges of index/middle, outside the fist
front_z = min(loc(fist['index'][2])[2], loc(fist['middle'][2])[2])   # PIP z (palm-side face of the fist)
T_tip = np.array([6.4, -0.2, front_z - 1.0])
T_ip  = np.array([5.6, -2.4, front_z - 1.1])
best=None
for b0 in range(0, 46, 5):
  for b1 in range(0, 91, 5):
    for b2 in range(0, 81, 5):
      for opp in range(0, 91, 5):
        t=pose('thumb',[math.radians(b0),math.radians(b1),math.radians(b2)], math.radians(opp))
        L=np.array([loc(p) for p in t])
        tip, ip = L[3], L[2]
        pen = max(0, L[2][2]-(front_z-0.8)) + max(0, L[3][2]-(front_z-0.8))   # must stay outside the fingers
        cost = np.linalg.norm(tip-T_tip) + 0.6*np.linalg.norm(ip-T_ip) + 3*pen
        if best is None or cost<best[0]: best=(cost,b0,b1,b2,opp,L)
print('front face z', round(front_z,1), 'targets tip', T_tip, 'ip', T_ip)
c,b0,b1,b2,opp,L=best
print('BEST thumb bends', b0,b1,b2,'opp',opp,'cost',round(c,2)); print(L)
