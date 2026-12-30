import bpy,sys,math
from mathutils import Vector
from PIL import Image,ImageDraw
for f in sys.argv[1:]:
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='in/'+f+'.glb'); M=[o for o in bpy.context.scene.objects if o.type=='MESH']
    lo=Vector((9e9,)*3); hi=-lo
    for o in M:
        for c in o.bound_box: q=o.matrix_world@Vector(c); lo=Vector(map(min,lo,q)); hi=Vector(map(max,hi,q))
    sc=bpy.context.scene; sc.render.engine='BLENDER_WORKBENCH' if False else 'CYCLES'; sc.cycles.samples=8; sc.cycles.use_denoising=True; w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(1,1,1,1); sc.view_settings.view_transform='Standard'
    cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera=cam; cam.data.type='ORTHO'; H=hi.z-lo.z+.1; px=1100; ims=[]
    for ax,name in ((0,'front'),(1,'side')):
        Wd=(hi[ax]-lo[ax])+.1; c=(lo+hi)/2; sc.render.resolution_x=int(px*Wd/H); sc.render.resolution_y=px; cam.data.ortho_scale=max(H,Wd); d=Vector((0,-1,0)) if ax==0 else Vector((1,0,0)); cam.location=c+d*20; cam.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); p=f'/tmp/r_{f}_{name}.png'; sc.render.filepath=p; bpy.ops.render.render(write_still=True)
        im=Image.open(p).convert('RGB'); D=ImageDraw.Draw(im); k=px/H
        X=lambda v:(v-(c[ax]-Wd/2))*k; Z=lambda v:px-(v-(c.z-H/2))*k
        a=math.ceil((c[ax]-Wd/2)*10)
        while a/10<c[ax]+Wd/2: D.line([X(a/10),0,X(a/10),px],fill=(255,0,0) if a==0 else (255,170,170)); D.text((X(a/10)+2,2),'%.1f'%(a/10),fill=(200,0,0)); a+=1
        a=math.ceil((c.z-H/2)*10)
        while a/10<c.z+H/2: D.line([0,Z(a/10),im.width,Z(a/10)],fill=(170,170,255)); D.text((2,Z(a/10)+1),'%.1f'%(a/10),fill=(0,0,200)); a+=1
        ims.append(im)
    S=Image.new('RGB',(sum(i.width for i in ims)+10,px)); x=0
    for i in ims: S.paste(i,(x,0)); x+=i.width+10
    S.save(f'/tmp/r_{f}.jpg',quality=90); print(f,lo[:],hi[:],S.size)
