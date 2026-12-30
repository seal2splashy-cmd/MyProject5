# Pistol contact grip (offline twin of UOperatorArmsComponent's contact grip)

The game's pistol grip is solved here first, against the real MetaHuman hand mesh and the Glock 21 parts,
and rendered with Blender (bpy) from the eye and from the sides - so the grip can be iterated without the PC.

* `grip_sim.py` - loads the exported body mesh/skeleton (`AH_HANDSIM_MESH`, Saved/Exports/operator_body_mesh.json),
  mirrors CalibrateRig, rigid-skins the hands, renders around the G21 parts (`AH_G21_OUT`, from
  Tools/prepare_glock21_blender.py).
* `grip3.py` - the solver that is ported to C++: palm flat on the grip section's tangent line (section = superellipse
  fitted to mesh slices, |x/2.75|^4.5 + |y/1.39|^4.5 = 1), knuckle placed by position, palm rolled 22 deg so the wrist
  drops under the beavertail, knuckle deviation so each finger curls round the grip axis, contact marching
  (each bone closes until its pad touches), trigger-finger IK onto the trigger face (above the guard bar), thumbs
  onto targets. The support hand wraps the convex hull of the grip + the firing fingers.
  `python3 grip3.py '{"fire_mcp_x":0.6}' tag eye,right,left,front` prints joints (g = clearance) and renders.
* `slice.py` (bpy) exports the frame mesh; `pen.py` / `where.py` measure how deep the hand skin goes into it.

Defaults in grip3.DEF == the UPROPERTY defaults under "Operator Arms|Pistol Grip".

## Measured against the skin (30 Dec 2026)

`solve2.py fire|sup|thumbl|thumbr|pic` finds the same numbers by search instead of by eye: it skins the real hand, measures how far every
finger pad and the palm are from the gun (or from the other hand's skin) and closes the gaps. Two things came out of it:
each finger bone has its own thickness (`perbone.py`; one number for all of them left the fingertips 6 mm short), and the left palm
belongs flat on the left panel with its knuckles well forward. Results are the defaults in OperatorArmsComponent.h ("FingerThickness" on down).
