import bpy,numpy as np
bpy.ops.wm.open_mainfile(filepath='/tmp/v2.blend'); me=next(o for o in bpy.data.objects if o.type=='MESH').data; nl=len(me.loops); u=np.empty(nl*2,np.float32); me.uv_layers.active.data.foreach_get('uv',u); u=u.reshape(-1,2); vi=np.empty(nl,np.int32); me.loops.foreach_get('vertex_index',vi); co=np.empty(len(me.vertices)*3,np.float32); me.vertices.foreach_get('co',co); co=co.reshape(-1,3)/100; mi=np.empty(len(me.polygons),np.int32); me.polygons.foreach_get('material_index',mi); ls=np.empty(len(me.polygons),np.int32); me.polygons.foreach_get('loop_start',ls); lt=np.empty(len(me.polygons),np.int32); me.polygons.foreach_get('loop_total',lt)
nm=[m.name.split('.')[0] for m in me.materials]
for k in('suit','skin_head'):
    s=ls[(mi==nm.index(k))&(lt==3)]; L=np.stack([s,s+1,s+2],1); np.concatenate([u[L].reshape(-1,6),co[vi[L]].reshape(-1,9)],1).astype(np.float32).tofile('/tmp/tri_%s.bin'%k); print(k,len(s),u[L].min(),u[L].max())
a=next(o for o in bpy.data.objects if o.type=='ARMATURE').data.bones; import json; json.dump({b.name:[c/100 for c in b.head_local] for b in a},open('/tmp/joints.json','w'))
