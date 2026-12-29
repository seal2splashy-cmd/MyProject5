# Who's on the last floor
The models come from Meshy and stay out of the repo, like everything made from them.
1. `Tools/quarters_people/thin2.py` (or `thin3.py` here): millions of triangles down to something a game can draw. The two Lookers with long hair fell apart when thinned, so `weld.py` closes them up first and `rebake.py` gives them new skin.
2. **The Warden, the Visitors, the Lookers**: `fit.py Name` (joints in `joints.py`). The MetaHumans' skeleton, so the husks' clips.
3. **The Omen, the Announcer, Zero, What You Left Behind**: `anyrig.py Name [render]`. Their own bones: wings, a neck like a horn, four arms, eight.
4. `sounds.py`: everybody's voices, and the building's.
