# Operator skin bake (combat-veteran detail)

Offline numpy bake that paints detail into the Operator MetaHuman's body textures in UV space. Everything is
placed by bind-pose 3D position, so it stays continuous across UV seams.

What it paints:
- olive, sun-weathered colour grade
- forearm and back-of-hand veins (raised in the normal map, bluish tint)
- sun spots and mottling on the sun-facing side
- sparse forearm hair
- healed scars: a 7 cm laceration with stitch marks on the left forearm, knuckle nicks on the right hand, shrapnel pits on the right forearm
- dirt on the fingertips, knuckles, palms and in creases (darker colour, rougher, less specular)
- v3 nails: the plate is found as the palest part of each fingertip (glossier, a touch more specular), grime under
  the free edge and in the side folds / cuticle (blurred in texture space - the fingertips are low-poly)
- v3 sweat: patchy sheen on the backs of the hands, forearms and upper arms (lower roughness, more specular) and
  ~2600 small sweat beads (raised domes in the normal map, glossy)

1. In the editor, export T_Body_BC_VT / T_Body_N_VT / T_Body_SRMF_VT to PNG, and dump the body mesh to
   operator_body_mesh.json (verts, tris, per-corner UVs, bone positions). The helper scripts for this live in
   Saved/dev/ on the PC.
2. `python raster.py 4096` writes raster_4096.npz (per-texel position, normal and coverage).
3. `python bake_skin.py` writes T_Body_{BC,N,SRMF}_AH.png at 4096. Copy them to Assets/Characters/OperatorSkin/.
   The paths at the top of both scripts point at the cloud workspace; change them if you run the scripts elsewhere.
4. In UE: `py "Tools/apply_operator_skin_ue59.py"`. Re-run it after every Operator re-assembly.
