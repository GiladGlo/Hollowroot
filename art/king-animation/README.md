# Hollow King authored animation sources

The Hollow King maps authored humanoid joints to his rigid armor and constrains both hands to the sword. Run the normal boss demo for the authored fight.

- `sword-heavy-slash-a-inplace.glb`: 23-frame in-place heavy slash, Quaternius Universal Animation Library 2, exported by KinemIQ. Source: https://kinemiq.app/animations/sword-heavy-slash-a/
- `UAL2_Standard.glb`: Quaternius Universal Animation Library 2 Standard, no-root-motion Godot/Unreal export. The preview uses `TreeChopping_Loop` as its overhead action and `Sword_Dash` as its lunge. Source: https://quaternius.com/packs/universalanimationlibrary2.html
- Both assets are CC0 1.0: https://creativecommons.org/publicdomain/zero/1.0/. The UAL2 archive used to obtain the latter had SHA-256 `4008ea208a604773a2b2177d965f0f5d3195498b5bf838c3f5785d68e95f2a68`.

Run `python tools/retarget/king_clip.py` with NumPy installed to regenerate `assets/hero/king_heavy_anims.bin`. The preview also uses `Sword_Idle` and `Walk_Loop` from the existing `hero_anims.bin`. The asset file contains model-space joint samples at 30 fps; gameplay owns horizontal movement. Attack clips blend with the idle/walk pose at windup and recovery, and weapon orientation follows the authored wrist with an overhead-grip correction.

Walk phase follows ground distance. Combat projects the rendered blade onto the gameplay plane during active swing frames. The overhead shockwave starts beneath the blade tip. The existing procedural poses cover the ward and death sequences.
