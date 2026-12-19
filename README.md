# Hollowroot

Hollowroot is a 2.5D action roguelite with procedurally generated levels. Fight with a sword, bow, and spells as you descend through the forest, caves, and ruins to face the Hollow King.

## Download and play

[Download Hollowroot v0.1.0 for Windows x64](https://github.com/GiladGlo/Hollowroot/releases/download/v0.1.0/Hollowroot-v0.1.0-windows-x64.zip)

1. Extract the entire ZIP.
2. Open the extracted folder and run `Hollowroot.exe`. Keep the `assets` folder beside the executable.
3. Use **A/D** to move, **Space** to jump, **Q** or **left click** to swing your sword, and **E** or **Shift** to dodge.

## Build from source

The Hollow King uses authored sword animations and planted turns. His melee attacks check the visible blade's path for contact. Run `Demo-Hollow-King.bat` after building to watch the fight.

Gameplay runs on a 2D plane inside a 3D world with dynamic lighting, fog, and wind-swayed foliage.

C++20 + raylib 5.5 (fetched automatically by CMake). Requires Visual Studio 2022 (C++ workload) + CMake + git.

- Build: double-click `build.bat` -> `release\Hollowroot.exe` (builds Debug and Release, runs `--selftest`, and copies runtime assets)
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

Contributor and AI navigation notes: see [AGENTS.md](AGENTS.md).

The boss animation sources and regeneration command are documented in [art/king-animation/README.md](art/king-animation/README.md).

To update GitHub, review and stage the files you want to publish, then run `push_github.bat` from `main`. It commits staged changes using `tools/commit_msg.txt` and pushes to `origin/main` when the update can fast-forward GitHub's branch.
