# The smiling woman: how her mesh is made

Outside Unreal, with Blender as a module (bpy). The paths in these are where they were last run; change them.

1. `body.py`   the suit out of the generated model: welded, rounded off, a skeleton, weights.
2. `build.py`  (runs `hair.py`) head straightened, ears off, the skin under her hair grown back, jaw, eyes that turn, strands of hair,
   brows, lashes, the shears. With a file name after it, writes `SKM_AH_Smile.fbx`.
3. `tri.py`, `bake.py head body` (with `bake.c` built as `bake.so`)  white skin, wool, satin, patent leather and gloves: `T_Smile_*.png`.
4. In Unreal: `Tools/smile_ue59.py`.

`voice.py` makes her shears and heels, then `voice_smooth.py` makes what she says and her laugh (it needs `voice.py` for the words).

The model itself, the FBX and the pictures aren't in the repo.
