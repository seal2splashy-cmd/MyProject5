import bpy,sys,math,os
from mathutils import Vector,Matrix,Quaternion
from PIL import Image
POSES=dict(rest={},walk=dict(thigh_l=(-28,0,0),calf_l=(18,0,0),thigh_r=(24,0,0),calf_r=(30,0,0),upperarm_l=(-55,0,0),lowerarm_l=(-35,0,0),upperarm_r=(-75,0,0),lowerarm_r=(-20,0,0),head=(-20,0,12)),
 reach=dict(upperarm_l=(-95,0,-10),upperarm_r=(-95,0,10),spine_03=(18,0,0),thigh_l=(-45,0,0),calf_l=(60,0,0),head=(-25,0,-20),hand_l=(-30,0,0)),
 spread=dict(upperarm_l=(0,-60,0),upperarm_r=(0,60,0),spine_02=(0,0,30),thigh_l=(0,-25,0),thigh_r=(0,25,0)))
for name in sys.argv[1:]:
    bpy.ops.wm.open_mainfile(filepath='/home/claude/lfoes/out/'+name+'.blend'); A=next(o for o in bpy.data.objects if o.type=='ARMATURE'); ob=next(o for o in bpy.data.objects if o.type=='MESH'); sc=bpy.context.scene
    sc.render.engine='CYCLES'; sc.cycles.samples=12; sc.cycles.use_denoising=True; sc.render.resolution_x=430; sc.render.resolution_y=560; sc.view_settings.view_transform='Standard'; w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.6,.6,.62,1)
    l=bpy.data.lights.new('l','SUN'); l.energy=2.2; o=bpy.data.objects.new('l',l); o.rotation_euler=(.8,.3,.5); sc.collection.objects.link(o); H=max((A.matrix_world@ob.matrix_local@Vector(c)).z for c in ob.bound_box) if False else 1.8*float(os.environ.get('H','1'))
    cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera=cam; cam.data.type='ORTHO'; cam.data.ortho_scale=H*1.25; ims=[]; Wm=A.matrix_world
    for p,D in POSES.items():
        for b in A.pose.bones: b.matrix_basis=Matrix()
        bpy.context.view_layer.update()
        for b in A.pose.bones:                       # parents first: turn about world axes through the bone's head
            if b.name in D:
                x,y,z=[math.radians(v) for v in D[b.name]]; Rw=(Matrix.Rotation(z,3,'Z')@Matrix.Rotation(y,3,'Y')@Matrix.Rotation(x,3,'X')).to_4x4(); m=b.matrix.copy(); t=Matrix.Translation(m.to_translation()); b.matrix=t@Rw@t.inverted()@m; bpy.context.view_layer.update()
        for az in (25,115):
            d=Vector((math.sin(math.radians(az)),-math.cos(math.radians(az)),.12)).normalized(); c=Vector((0,0,H*.48)); cam.location=c+d*12; cam.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); sc.render.filepath='/tmp/p.png'; bpy.ops.render.render(write_still=True); ims.append(Image.open('/tmp/p.png').convert('RGB').copy())
    S=Image.new('RGB',(430*len(ims),560)); [S.paste(i,(k*430,0)) for k,i in enumerate(ims)]; S.save('/tmp/pose_'+name+'.jpg',quality=88)
