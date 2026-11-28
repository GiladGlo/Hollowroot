# Hollowroot (working title) - M0 prototype, 2.5D renderer

Renderer: 3D world on a tilted camera (gameplay on a 2D plane), sun shadows, fog, point lights,
wind-swayed foliage, bloom + vignette. All meshes are procedural for now (src/Render3D.cpp).

C++20 + raylib 5.5 (fetched automatically by CMake). Requires Visual Studio 2022 (C++ workload) + CMake + git.

- Build: double-click `build.bat` -> `build\Release\Hollowroot.exe` (also runs `--selftest`)
- `Hollowroot.exe --selftest` : formula + 1,200-level generator checks (headless)
- `Hollowroot.exe --shot [frame]` : starts next to a wave, saves `shot.png` at that frame (default 150)
- `--spells` start with all spells learned; `--shot F --cast N` casts spell N (0-3) just before the capture
- `--bot` auto-player, `--depth N` start depth (combine with `--shot` for visual tests)

Sprites: HD-2D painted characters. Workflow in `art/README.md`: paint pose strips from `assets/pose_refs/strips` in ChatGPT,
save to `art/<character>/<anim>.png`, run `python tools/pack_sprites.py <character>`. `--bake` regenerates pose refs. F3 toggles sprites/3D.

Linux test build (Claude, on this PC's VM): `tools/linux/build.sh` -> `build-linux/Hollowroot` (run with `xvfb-run`).
`--sim N` runs N seconds of headless bot play and prints kills / enemy pit falls / deaths.

Controls: A/D move, SPACE/Up jump, Q/LMB sword (3-hit combo), W/RMB bow, 1-4 spells,
E/SHIFT dodge roll, TAB character sheet (1-5 spend attribute points, 6-9 rank up spells), ESC pause.

Magic: Firebolt (burn + splash), Frost Nova (freeze, then slow; hitting a frozen wolf shatters it for x1.5),
Chain Lightning (jumps between up to 4-5 wolves), Root Snare (holds wolves on the ground in front of you).
Spells are learned from scrolls: one is hidden on every depth (depth 1: Firebolt, near the start), and wolves
drop them (elites 35%). Extra scrolls rank a spell up. Intellect raises mana, mana regen and spell damage.
