import os
HERE = os.path.dirname(os.path.abspath(__file__))
import bpy, numpy as np, json, os
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=os.path.join(os.environ.get('AH_G21_OUT', '/home/claude/glock/out'), 'SM_AH_G21_Frame.fbx'))
o=bpy.context.selected_objects[0]
M=np.array(o.matrix_world)
V=np.array([tuple(M@np.array([*v.co,1.0]))[:3] for v in o.data.vertices])*100
V[:,1]*=-1   # back to UE (Y right)
F=[list(p.vertices) for p in o.data.polygons]
np.save(HERE + '/frame_v.npy',V); json.dump(F,open(HERE + '/frame_f.json','w'))
print(V.min(0),V.max(0),len(V))
