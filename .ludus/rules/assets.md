---
title: "ASSETS"
keywords: []
added_by: "user"
updated: "2026-12-04"
---
ASSETS
- Prefixes: SM_AH_ static, SK_AH_ skeletal, T_AH_ textures, M_AH_ materials, MI_AH_ instances, SW_ sound waves, A_ animations.
- Gaunt: /Game/Generated/Anomaly/Gaunt/SK_AH_Gaunt with clips in /Anims named exactly A_Gaunt_Idle, A_Gaunt_Walk, A_Gaunt_Run, A_Gaunt_Attack, A_Gaunt_Death (in place, no root motion, ~1.9 m tall, thin and long-armed).
- First-person arms are posed by code (IK + finger curl). Don't add arm anims or an AnimBP to them.
- Props: pivot bottom-centre, front faces +Y, simple collision only (boxes/UCX), never complex-as-simple on props.
- Textures: 2K max, DirectX normals, packed MR (G = roughness, B = metallic).
