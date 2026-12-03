glTF 2.0 Rigged Weapon Viewmodels (packages/models/weapons_glb/)

This folder holds the rigged, PBR-textured glTF 2.0 (.glb) weapon viewmodels
used when `gltfviewmodels` is enabled (toggled in Settings -> Video & Post-FX
or the Dev Overlay):

  knife.glb
  pistol.glb
  carbine.glb
  shotgun.glb
  subgun.glb
  sniper.glb
  assault.glb
  grenade.glb
  akimbo.glb

Generation & Overrides:
  - Run `python tools/build_gltf_viewmodels.py` from the repository root to
    (re)generate all 9 .glb files from the AssaultCube `tris_high.md3` models
    with 4-joint skeletons, embedded albedo + procedural normal/metallic-roughness
    maps, and 7 skeletal clips (`idle`, `ads`, `fire`, `reload`, `sprint`,
    `draw`, `inspect`).
  - Weapon variants automatically swap the `"weapon"` material albedo with
    `packages/models/weapons/<variant>/skin_weapon.jpg` at runtime.
  - To drop in custom artist-authored .glb models, replace any individual .glb
    above; AssaultCube automatically falls back to MD3 if a .glb is missing.
