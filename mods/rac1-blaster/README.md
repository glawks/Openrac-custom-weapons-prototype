# RaC1 Blaster (custom weapon test)

The Blaster from the first Ratchet & Clank as a custom weapon in Going Commando, built on
[openrac-weapons](../openrac-weapons) (0.7.0 or later). Phase 4c of the custom weapons prototype
(docs/12-phase4c-plan.md).

- **License:** GPL-3.0-or-later (see LICENSE). Its numbers follow the Blaster's code in the RaC1
  NTSC decomp (Lombyte, GPL-3.0). The rest of this repository is MIT. Source:
  https://github.com/glawks/Openrac-custom-weapons-prototype (mods/rac1-blaster).
- **No game data is shipped.** openrac-weapons copies the Blaster's model from your own prepared
  RaC1 data (RaC1 installed and extracted in the OpenRAC launcher).
- **What it does:** registers "rac1-blaster/blaster" through openrac-weapons' service
  (include/openrac-weapons/service.h). openrac-weapons shows it in hand (Lancer pose, RaC1
  model), keeps its ammo, XP and levels, and blocks the Lancer's fire. This mod fires bolts at
  RaC1's rate, with RaC1's auto-aim, and moves them itself. It asks the game's collision what
  they hit (the collision triangles near each step, and creatures as spheres) and posts hits to
  enemies as the weapon in hand, so kills give the Blaster XP. Each bolt is a prop of a small
  glowing mesh the mod writes itself (bolt.glb). No sounds yet.
- **Use:** OpenRAC's menu, tab "RaC1 Blaster", "Put the Blaster in hand". Tune damage, speed,
  range, auto-aim and the model's placement in its settings.
