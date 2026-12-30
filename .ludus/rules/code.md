---
title: "CODE"
keywords: []
added_by: "user"
updated: "2026-12-04"
---
CODE
- All gameplay, HUD and menus are C++ (AMyHUD draws on the canvas). No Blueprint logic, no UMG.
- Legacy input only (DefaultInput.ini axis/action mappings + BindKey). Never add Enhanced Input.
- Code loads assets by SOFT PATH and skips anything missing. Never rename or move assets under /Game/Generated, /Game/ForestResearch or /Game/Generated/Anomaly/Gaunt without telling me which C++ path changes.
