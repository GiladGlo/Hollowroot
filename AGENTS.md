# Working on Hollowroot

Hollowroot is a C++20/raylib game. Gameplay uses a 2D tile world; the scene is rendered in 3D. Prefer focused changes that preserve gameplay, visuals, save compatibility, and existing assets unless the task calls for changing them. Read the relevant code before editing; large classes are implemented across multiple files.

## Find the right code

- `src/main.cpp`: startup, command-line modes, and the main loop. `src/SelfTest.cpp`: headless regression suite invoked by `--selftest`.
- `src/Game.h`: shared game and entity state. `src/Game*.cpp`: gameplay, including player, enemies, combat, UI, and bosses. `src/GameInternal.h`: gameplay helpers shared across implementation files.
- `src/World.h` and `src/World.cpp`: tile coordinates, procedural generation, validation, and collision. World positions are in pixels; a tile is 32 pixels. Positive y points down.
- `src/Render3D.h`, `src/Render3D.cpp`, `src/R3D*.cpp` and `src/*3D.cpp`: renderer, level geometry, effects, and character models. `src/R3DInternal.h` holds shared rendering helpers.
- `src/Rpg.h`, `src/Items.*`, `src/Skills.*`: progression, gear, and skill definitions. `src/SaveGame.cpp`: save/load and campfires; saves include a version and regenerate the level from seed and depth. Preserve old saves when changing this format.
- `src/Audio.*`, `src/Controls.*`, `src/Display.cpp`, `src/UiFont.*`: audio, input, display, and UI font support. `assets/` contains runtime assets; `art/` and `tools/` contain source material and asset scripts.

CMake automatically includes `src/*.cpp`. Keep declarations in headers and definitions in an appropriate existing subsystem file; extract a separate file when that makes a coherent responsibility easier to find. Follow surrounding style and avoid unrelated reformatting.

## Build and check

From the repository root on Windows, `build.bat nopause` configures and builds Release and Debug, runs the Debug self-test, then copies the release executable and runtime assets to `release/`. It writes `build.log` and can overwrite files in `release/`. CMake fetches raylib 5.5 unless `RAYLIB_SOURCE_DIR` is supplied. The script needs Visual Studio C++ tools and CMake.

For an incremental check without packaging, run `cmake --build build --config Debug` followed by `build\Debug\Hollowroot.exe --selftest` from the repository root. The self-test returns nonzero on failure and includes 1,200 generated levels and gameplay regression checks. Add a focused regression check when changing behavior that can be tested headlessly. Other useful modes include `--sim N` (bot simulation), `--exittest N` (depth exits), and `--shot [frame]` (visual capture); see `src/main.cpp` for their arguments and side effects. Visual modes require a window and may write screenshots or logs in the working directory.

Check `git status --short` before editing and preserve existing user changes. Do not commit generated build outputs, saves, screenshots, or unrelated asset changes. The release build uses the Windows GUI subsystem, so use Debug when reading self-test console output. For visual, audio, or input changes, supplement headless checks with a suitable in-game check when possible and report if that was not done.
