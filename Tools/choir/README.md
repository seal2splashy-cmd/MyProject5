# The Choir: how its three bodies are made

One creature, three stages: the Vestment (robe of skin), the Bellows (ribcage and lungs), the Listeners (seven heads on seven arms).
Outside Unreal, with Blender as a module. The paths in these are where they were last run; change them.

1. `cut.py`     the generated models down to 320-380k triangles, in metres, standing on the floor, facing -Y.
2. `vest1.py`, `vest2.py`   the Vestment: finds heads, feet, hands and the faces under the skin; 96 bones, weights.
3. `rigs.py b|l`, `rigs2.py b|l`   the other two: legs, necks and heads traced along the surface; lungs that swell; a neck for the head that had none.
4. `export.py v|b|l`   `SKM_AH_Choir_*.fbx`. The Vestment's skin is in eight material slots (`piece_0..7`); green vertex colour is how far in from
   the edge of its piece a point is, so a piece can tear open from its middle.
`pose.py` poses a body without Blender's armature, for tests.

The models, FBX files and pictures aren't in the repo.
