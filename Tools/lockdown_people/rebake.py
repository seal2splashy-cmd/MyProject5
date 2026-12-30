"""rebake.py Name:tris:pixels   when the texture's in too many pieces to thin: weld it, thin it, unwrap it again and bake the real one onto it"""
import bpy,bmesh,sys,math,numpy as np,os
from mathutils import Matrix
name,t,px=sys.argv[1].split(':'); t=int(t); px=int(px); S=bpy.context.scene
bpy.ops.wm.read_factory_settings(use_empty=True); S=bpy.context.scene; bpy.ops.import_scene.gltf(filepath='mid/%s.glb'%name); hi=[o for o in S.objects if o.type=='MESH'][0]; hi.data.transform(hi.matrix_world); hi.parent=None; hi.matrix_world=Matrix(); hi.name='hi'
P=np.load('mid/%s_w.npz'%name); me=bpy.data.meshes.new('lo'); me.vertices.add(len(P['v'])); me.vertices.foreach_set('co',P['v'].ravel()); T=P['t']; me.loops.add(T.size); me.loops.foreach_set('vertex_index',T.ravel()); me.polygons.add(len(T)); me.polygons.foreach_set('loop_start',np.arange(0,T.size,3)); me.update(calc_edges=True); me.validate(); lo=bpy.data.objects.new('lo',me); S.collection.objects.link(lo); lo.matrix_world=hi.matrix_world
me.transform(Matrix.Rotation(math.radians(90),4,'X')); print(name,'welded',len(me.polygons),[round(v,2) for v in lo.dimensions],[round(v,2) for v in hi.dimensions],flush=True)
[setattr(p,'use_smooth',True) for p in me.polygons]; bpy.context.view_layer.objects.active=lo; bpy.ops.object.select_all(action='DESELECT'); lo.select_set(True)
# hair's a thousand little pieces, all the same colour: it can share one corner. The rest of her gets the picture to herself
from mathutils.kdtree import KDTree
hme=hi.data; I=next(n for n in hme.materials[0].node_tree.nodes if n.type=='TEX_IMAGE' and any(l.to_socket.name=='Base Color' for o_ in n.outputs for l in o_.links)).image; W,H=I.size; px_=np.empty(W*H*4,np.float32); I.pixels.foreach_get(px_); px_=px_.reshape(H,W,4)[...,:3].mean(-1); nl=len(hme.loops); uv=np.empty(nl*2,np.float32); hme.uv_layers.active.data.foreach_get('uv',uv); uv=uv.reshape(-1,2)[::7]; vi=np.empty(nl,int); hme.loops.foreach_get('vertex_index',vi); co=np.empty(len(hme.vertices)*3,np.float32); hme.vertices.foreach_get('co',co); co=co.reshape(-1,3)[vi[::7]]; lum=px_[(np.clip(uv[:,1],0,.9999)*H).astype(int),(np.clip(uv[:,0],0,.9999)*W).astype(int)]
from scipy.spatial import cKDTree
lc=np.array([p.center[:] for p in me.polygons]); d,i=cKDTree(co).query(lc,k=12); dark=lum[i].mean(1)<float(os.environ.get('DARK','.16')); dark&=lc[:,2]>lo.dimensions.z*.45; print('hair',int(dark.sum()),'of',len(dark),flush=True)
me.uv_layers.new(name='UVMap'); [setattr(p,'select',not k) for p,k in zip(me.polygons,dark)]; bpy.context.tool_settings.mesh_select_mode=(False,False,True)
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.uv.smart_project(angle_limit=math.radians(66),island_margin=.0006,area_weight=.3); bpy.ops.object.mode_set(mode='OBJECT')
U=me.uv_layers.active.data; q=np.array([l.uv[:] for l in U]); q[:]=q*.87+(.13,.13) if dark.any() else q; vv=np.array([v.co[:] for v in me.vertices]); mn,mx=vv[:,:].min(0),vv.max(0)
if dark.any():
    dk=[l for p,k in zip(me.polygons,dark) if k for l in p.loop_indices]; w=np.array([vv[me.loops[l].vertex_index] for l in dk]); a,b=w.min(0),w.max(0); q[dk]=np.stack([(w[:,0]-a[0])/(b[0]-a[0])*.12+.003,(w[:,2]-a[2])/(b[2]-a[2])*.95+.02],1)
[setattr(l,'uv',x) for l,x in zip(U,q.tolist())]
S.render.engine='CYCLES'; S.cycles.samples=1; m=bpy.data.materials.new('body'); m.use_nodes=True; me.materials.append(m); N=m.node_tree.nodes; os.makedirs('tex',exist_ok=True)
hm=hi.data.materials[0]; hn=hm.node_tree; bs=next(n for n in hn.nodes if n.type=='BSDF_PRINCIPLED'); im={}
def src(sock):
    l=bs.inputs[sock].links; return l[0].from_socket if l else None
out=next(n for n in hn.nodes if n.type=='OUTPUT_MATERIAL'); em=hn.nodes.new('ShaderNodeEmission'); cc=hn.nodes.new('ShaderNodeCombineColor')
def bake(key,typ,ns):
    g=bpy.data.images.new(name+key,px,px,is_data=ns); q=N.new('ShaderNodeTexImage'); q.image=g; N.active=q; bpy.ops.object.select_all(action='DESELECT'); hi.select_set(True); lo.select_set(True); bpy.context.view_layer.objects.active=lo
    bpy.ops.object.bake(type=typ,use_selected_to_active=True,cage_extrusion=.012,max_ray_distance=.03,margin=6,normal_space='TANGENT',normal_g='POS_Y'); g.filepath_raw=os.path.abspath('tex/%s_%s.png'%(name,key)); g.file_format='PNG'; g.save(); im[key]=g; print(' baked',key,flush=True)
bake('n','NORMAL',True); hn.links.new(em.outputs[0],out.inputs[0]); hn.links.new(src('Base Color'),em.inputs[0]); bake('bc','EMIT',False)
r,mt=src('Roughness'),src('Metallic'); cc.inputs[0].default_value=1; (hn.links.new(r,cc.inputs[1]) if r else setattr(cc.inputs[1],'default_value',.6)); (hn.links.new(mt,cc.inputs[2]) if mt else None); hn.links.new(cc.outputs[0],em.inputs[0]); bake('orm','EMIT',True)
bpy.data.objects.remove(hi); N.clear(); o=N.new('ShaderNodeOutputMaterial'); b=N.new('ShaderNodeBsdfPrincipled'); L=m.node_tree.links; L.new(b.outputs[0],o.inputs[0]); a=N.new('ShaderNodeTexImage'); a.image=im['bc']; L.new(a.outputs[0],b.inputs['Base Color']); a=N.new('ShaderNodeTexImage'); a.image=im['orm']; q=N.new('ShaderNodeSeparateColor'); L.new(a.outputs[0],q.inputs[0]); L.new(q.outputs[1],b.inputs['Roughness']); L.new(q.outputs[2],b.inputs['Metallic']); a=N.new('ShaderNodeTexImage'); a.image=im['n']; k=N.new('ShaderNodeNormalMap'); L.new(a.outputs[0],k.inputs[1]); L.new(k.outputs[0],b.inputs['Normal'])
for g in im.values(): g.pack()
bpy.ops.export_scene.gltf(filepath='light/%s.glb'%name,export_format='GLB',export_image_format='JPEG',export_jpeg_quality=92); print('ok',name,len(me.polygons))
