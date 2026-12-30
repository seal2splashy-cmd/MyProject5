# Rigging the people in the quarters

The models come out of Meshy and stay out of the repo. `fit.py <name>` (Blender's Python) puts one on the MetaHumans' skeleton in the pose it was made in:

1. `ruler.py <name>` draws it from the front and the side with a grid in metres. Read the joints off it into `joints.json`.
2. `fit.py <name>` moves the skeleton's bones there, works out which bit of skin belongs to which bone, cuts arms loose from the hips they were hanging against and patches what was hidden behind them, and writes `out/SKM_AH_Q_<name>.fbx`.
3. `pose.py <name>` bends it about, to look at.
4. Copy the FBX and the three maps (`T_Res_<name>_bc`, `_n`, `_orm`) to `Saved/dev/people` and run `Tools/quarters_people_ue59.py` in Unreal.

`tex.py in.glb outdir name` takes the pictures out of the .glb. `hat.py` does the Hat Man, who's only a shape. The Table has bones of its own: `tab0.py` (thins it out), `tablerig.py`, and `tabpose.py` to look at it.

**The chapel (AHExtra.h).** `fit.py Extra` first. `drape.py Sit|Hunch|Kneel|Floor|Pew` poses him, lets a blanket down over him (its own cloth solver, about three minutes each), and `rig.py Sit Hunch Kneel Floor Pew` puts that on bones that rest the way he's sitting. Then `Tools/chapel_ue59.py` in Unreal. Voices: `sounds_chapel.py`.
`thin2.py Name:triangles` makes a model of any size light without loading all of it into Blender.
