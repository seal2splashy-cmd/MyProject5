import bpy,numpy as np,math
from mathutils import Vector as V,Matrix,Quaternion as Q
from PIL import Image
bpy.ops.wm.open_mainfile(filepath='out/table.blend'); sc=bpy.context.scene; o=bpy.data.objects['SKM_AH_Q_Table']; ar=bpy.data.objects['Rig']; o.modifiers.clear(); me=o.data; Z=np.load('/tmp/tablew.npz'); X,W,half=Z['X'],Z['W'],Z['half']
N=[g.name for g in o.vertex_groups]; R={b.name:b.head_local.copy() for b in ar.data.bones}; UP={b.name:(b.parent.name if b.parent else None) for b in ar.data.bones}
def swivel(a,ap,b,bp):
    f=lambda x,y:(lambda x,z:Matrix((x,z.cross(x),z)).transposed())(x.normalized(),x.cross(y).normalized()); return (f(b,bp)@f(a,ap).transposed()).to_quaternion()
def pose(body,feet={},extra={}):
    P,T={},{}
    for k in N:
        u=UP[k]; T[k]=(body.to_quaternion() if u is None else T[u]); T[k]=extra.get(k,Q())@T[k] if u else T[k]; P[k]=body@R[k] if u is None else P[u]+T[u]@(R[k]-R[u])
    for i in range(1,11):
        a,b,c=['leg_%02d_%d'%(i,j) for j in (1,2,3)]; hip=P[a]; RA,RB,RW=R[b]-R[a],R[c]-R[b],R[c]-R[a]; to=feet.get(i,R[c])-hip; L1,L2=RA.length,RB.length; D=min(max(to.length,abs(L1-L2)+.03),(L1+L2)*1.18); st=max(1,D/(L1+L2-.006)); L1*=st; L2*=st; to.normalize(); rd=RW.normalized(); rp=(RA-rd*RA.dot(rd)).normalized(); t=T[UP[a]]@rp+V((0,0,.35)); bend=(t-to*t.dot(to)).normalized(); co=max(-1,min(1,(L1*L1+D*D-L2*L2)/(2*L1*D))); kn=hip+to*(L1*co)+bend*(L1*math.sqrt(1-co*co)); en=hip+to*D
        P[a],P[b],P[c]=hip,kn,en; T[a]=swivel(RA,rp,kn-hip,bend); T[b]=swivel(RB,rp,en-kn,bend); T[c]=Q()
        # what hangs off them
    Y=np.zeros_like(X)
    for j,k in enumerate(N): M=np.array(T[k].to_matrix()); Y+=W[:,j:j+1]*((X-np.array(R[k]))@M.T+np.array(P[k]))
    return Y
F={i:R['leg_%02d_3'%i].copy() for i in range(1,11)}
def shift(d,**k): return {i:F[i]+V(d.get(i,(0,0,0))) for i in F}
A=lambda x,y,z:Q((1,0,0),math.radians(x))@Q((0,1,0),math.radians(y))@Q((0,0,1),math.radians(z))
poses=[pose(Matrix.Translation((0,0,0)),F),
 pose(Matrix.Translation((0,0,-.16))@Matrix.Rotation(math.radians(4),4,'Y'),shift({1:(0,-.25,.1),3:(0,.2,0),5:(0,-.2,.12),7:(0,-.25,.1),9:(0,.22,0),2:(0,.18,0),6:(0,.22,0),8:(0,-.2,.1)}),{'head_A':A(-25,0,20),'neck_A':A(-10,0,0),'head_B':A(-20,10,-20),'neck_D':A(-15,0,0),'head_D':A(-20,0,30)}),
 pose(Matrix.Translation((0,0,.35))@Matrix.Rotation(math.radians(-14),4,'X'),shift({1:(0,-.05,.7),2:(-.1,-.1,.7),6:(0,-.05,.7),7:(.1,-.1,.7),3:(-.1,0,.3),8:(.1,0,.3)})),
 pose(Matrix.Translation((0,0,.12))@Matrix.Rotation(math.radians(0),4,'X'),F,{'body_l':A(0,18,0),'body_r':A(0,-18,0)})]
sc.render.engine='CYCLES'; sc.cycles.samples=10; sc.cycles.use_denoising=True; sc.render.resolution_x=900; sc.render.resolution_y=560; sc.view_settings.view_transform='Standard'; w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.7,.7,.72,1)
l=bpy.data.lights.new('l','SUN'); l.energy=2.; L=bpy.data.objects.new('l',l); L.rotation_euler=(.7,.3,.5); sc.collection.objects.link(L); cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera=cam; cam.data.type='ORTHO'; cam.data.ortho_scale=5.; I=[]
for Y in poses:
    me.vertices.foreach_set('co',Y.ravel()); me.update()
    for az,el in ((20,14),(75,20)):
        a,e=math.radians(az),math.radians(el); d=V((math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e))); cam.location=V((0,0,.7))+d*12; cam.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); sc.render.filepath='/tmp/q.png'; bpy.ops.render.render(write_still=True); I.append(Image.open('/tmp/q.png').convert('RGB').copy())
S=Image.new('RGB',(1800,560*len(poses))); [S.paste(i,(k%2*900,k//2*560)) for k,i in enumerate(I)]; S.save('/tmp/table.jpg',quality=86)
