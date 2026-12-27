# Who lives on the farm
The models come from Meshy and stay out of the repo, like everything made from them. These are the scripts that turn them into something that can move.

1. `thin.py Name:faces ...` - `ffoes/in/Name.glb` -> a lighter `in/Name.glb`.
2. **Starved, Bloom, Redcap**: `Tools/quarters_people/fit.py Name` with the joints in `joints.json`. They get the MetaHumans' skeleton, so they use the same clips as the husks.
3. **Flock**: `flock0.py` turns it to face -Y, `flockrig.py` gives it a back in two halves, a neck, a head and four legs with a knee each.
4. **Orchard**: `treerig.py` makes ten boughs of three bones, a trunk and a face. `hearts.py` finds the hearts by their colour, then `treerig.py` again gives twenty of them a bone each, so they can hang, beat and burst.
5. `statics.py`: the hanging meat, the heart and ear plants, the roots.
6. `Tools/quarters_people/tex.py in.glb outdir Name` for the pictures.

Everything goes to `Saved/dev/farm` on the PC. Then, in Unreal: `farm_people_ue59.py`, and `build_farm_ue59.py things`.
`sounds.py` makes `Assets/Audio/SW_F_*.wav` (all of it made up from scratch; the voice is espeak-ng).
