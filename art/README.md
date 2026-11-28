# Hollowroot — painted sprite workflow (ChatGPT)

The game draws characters as **HD-2D billboards**: 256 x 256 px painted frames standing in the 3D forest, lit by the sun and torches and casting real shadows. Until a character is painted, the game uses its 3D model (F3 toggles sprites / 3D in-game).

## How it works

1. **Pose references** are already in `assets/pose_refs/strips/` — one PNG strip per animation (e.g. `player_run.png`, 8 frames). They are renders of the current 3D characters, so the poses, timing and frame spacing are exactly what the game expects.
2. In ChatGPT, **upload one strip** and use the prompt below. ChatGPT repaints every frame in the painted style, keeping each pose.
3. Save the result as `art/<character>/<anim>.png` — e.g. `art/player/run.png`, `art/wolf1/lunge.png`.
4. Run the packer (or ask Claude to): `python tools/pack_sprites.py player`. It removes the background, matches every frame's size and position to its pose reference, and writes `assets/sprites/player.png` + `.anim`.
5. Run `build.bat` — sprites are copied to `release\assets` and appear in the game. Unpainted animations keep using the reference frames, so you can paint one strip at a time.

Order of work: `player_idle` first (it sets the character's scale), then `run`, `attack1-3`, `jump`, `bow`, `roll`, `hurt`; then `wolf0_*`, `wolf1_*`, `wolf2_*`.

## Style bible (paste at the top of every prompt)

> Hand-painted 2D fantasy game sprite, in the style of Hollow Knight / Ori and the Blind Forest but more detailed: soft painterly shading, clean readable silhouette, subtle dark outline, warm light from the upper left, gentle rim light. No text, no UI, no ground, no shadows on the floor. Transparent background (if transparency is not possible, a perfectly flat solid #FF00FE magenta background).

## Prompt template

> [Style bible]
> This image is a pose-reference strip of **N** animation frames for a side-scrolling game, character facing right, three-quarter view. Repaint **every frame** as **[CHARACTER]**. Keep each frame in exactly the same position, size, pose and spacing as the reference (same number of frames, left to right, evenly spaced, same image width and height). Keep the character identical between frames — same proportions, colours and costume details. Do not add or remove frames.

## Characters

**player — "the Wanderer"**
> a young adventurer with tousled chestnut hair, determined face, deep blue wool tunic under a fitted brown leather vest with a brass buckle belt, dark crimson travelling cape, brown leather boots and bracers, a slender steel longsword with a gold crossguard (held in the front hand), a short wooden recurve bow when shooting

Animations: idle 6 · run 8 · jump 2 (rising, falling) · attack1 5 (overhead slash down) · attack2 5 (rising upward slash) · attack3 6 (heavy finishing slash) · bow 4 (draw and release) · roll 6 (forward dodge roll) · hurt 2 (knocked back)

**wolf0 — Grey Wolf** (base form)
> a lean grey forest wolf, ash-grey fur with lighter cream chest and muzzle, amber-yellow eyes, slightly scruffy fur

**wolf1 — Dire Wolf** (evolved form)
> a larger, heavier dire wolf with dark slate-violet fur, a row of bony spikes along the spine, scars, glowing orange eyes, bared teeth

**wolf2 — Shadow Wolf** (corrupted form)
> a corrupted shadow wolf, near-black fur with glowing violet veins and crystal spikes along the spine, wisps of purple smoke trailing from its fur, glowing magenta eyes

Wolf animations: idle 4 · run 6 · windup 3 (crouch before pouncing, jaws open) · lunge 3 (leaping bite) · hurt 2

## Tips

- If ChatGPT changes the frame count or spacing, say: *"Keep exactly N evenly spaced frames on one row, same canvas size as the reference."*
- If the character drifts between frames, paint fewer at once: ask for the first half of the strip, then the second half with the first result attached as the character reference, and join them side by side.
- Higher-resolution output is fine — the packer scales everything to the reference size.
