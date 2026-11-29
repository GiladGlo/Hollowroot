# Build the game's sound set (assets/sfx/*.ogg) from the CC0 packs in art/sfx (Kenney + OpenGameArt).
# Every clip: mono 44.1 kHz, leading silence trimmed, peak-normalised to a per-sound level, short fade-out.
# Loops get a crossfaded seam. Variants are numbered name_0.ogg, name_1.ogg ... (the game picks one at random).
import glob, os, subprocess, numpy as np
R = os.path.join(os.path.dirname(__file__), '..', '..')
A = os.path.join(R, 'art', 'sfx'); O = os.path.join(R, 'assets', 'sfx')
os.makedirs(O, exist_ok=True)
SR = 44100

def load(p):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True).stdout
    return np.frombuffer(raw, np.float32).copy()

def save(x, p):
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'libvorbis', '-q:a', '4', p], input=x.astype(np.float32).tobytes(), check=True)

def trim(x, thr=0.02):
    idx = np.nonzero(np.abs(x) > thr * max(1e-6, np.abs(x).max()))[0]
    if len(idx) == 0: return x
    a = max(0, idx[0] - int(0.004 * SR)); b = min(len(x), idx[-1] + int(0.03 * SR))
    return x[a:b]

def loudest(x, dur):
    n = int(dur * SR)
    if len(x) <= n: return x
    e = np.convolve(x * x, np.ones(2048) / 2048, 'same')
    i = int(np.argmax(e)); a = max(0, min(len(x) - n, i - int(0.15 * SR)))
    return x[a:a + n]

def process(x, peak_db, maxdur=None, loop=False, start=0.0, crack=None):
    if start: x = x[int(start * SR):]
    if crack: x = loudest(x, crack)
    if not loop: x = trim(x)
    if maxdur and len(x) > maxdur * SR: x = x[:int(maxdur * SR)]
    if loop:                                                    # crossfade the tail into the head
        f = min(int(0.6 * SR), len(x) // 4)
        head, tail = x[:f], x[-f:]
        w = np.linspace(0, 1, f, dtype=np.float32)
        x = np.concatenate([tail * (1 - w) + head * w, x[f:-f]])
    else:
        f = min(int(0.04 * SR), len(x) // 3)
        x[-f:] *= np.linspace(1, 0, f, dtype=np.float32)
    pk = np.abs(x).max()
    if pk > 0: x = x / pk * 10 ** (peak_db / 20)
    return x

# name: (glob patterns relative to art/sfx, peak dB, max seconds, extra opts)
K0, K1, K2 = 'k0/Audio/', 'k1/Audio/', 'k2/Audio/'
C1, C2, RP = 'oga/80-CC0-creature-SFX_0/', 'oga/80-CC0-creature-sfx-2/', 'oga/80-CC0-RPG-SFX_0/'
BF, S1 = 'oga/sfx_breaking_and_falling/', 'oga/single/'
M = {
    # hero & combat
    'step_grass':  ([K1 + 'footstep_grass_*.ogg'], -14, 0.4, {}),
    'step_wood':   ([K1 + 'footstep_wood_*.ogg'], -13, 0.4, {}),
    'jump':        ([K2 + 'cloth*.ogg'], -12, 0.5, {}),
    'land':        ([K1 + 'impactSoft_medium_*.ogg'], -8, 0.5, {}),
    'roll':        ([K2 + 'cloth*.ogg', 'oga/swishes/swishes/swish-1[0-3].wav'], -10, 0.6, {}),
    'swing':       (['oga/sword_-_starninjas_1/sword - StarNinjas/sword.[1-5].ogg'], -6, 0.6, {}),
    'hit':         ([K1 + 'impactPunch_medium_*.ogg', RP + 'blade_0*.ogg'], -4, 0.5, {}),
    'hit_heavy':   ([K1 + 'impactPunch_heavy_*.ogg'], -3, 0.6, {}),
    'hurt':        (['oga/slightscreams/slightscream-0[1-8].flac'], -5, 0.7, {}),
    'die':         (['oga/slightscreams/slightscream-1[2-5].flac'], -3, 1.4, {}),
    'bow_draw':    ([K2 + 'creak*.ogg'], -10, 0.7, {}),
    'bow_release': (['oga/swishes/swishes/swish-[2-6].wav'], -6, 0.4, {}),
    'arrow_wood':  ([K1 + 'impactWood_light_*.ogg'], -8, 0.4, {}),
    'levelup':     (['oga/SoundPack01/Rise0[1-3].aif'], -6, 2.0, {}),
    'orb':         ([RP + 'item_gem_*.ogg'], -14, 0.6, {}),
    'coins':       ([RP + 'item_coins_*.ogg'], -8, 1.0, {}),
    'learn':       ([S1 + 'magical_7_0.ogg'], -5, 1.6, {}),
    'heal':        ([S1 + 'magical_4.ogg'], -8, 1.6, {}),
    # spells
    'fire_cast':   ([RP + 'spell_fire_*.ogg'], -5, 1.0, {}),
    'explode':     ([S1 + 'explosion.wav', 'oga/25-CC0-bang-sfx/bang_0[1-5].ogg'], -2, 1.4, {}),
    'explode_big': (['oga/25-CC0-bang-sfx/cannon_0*.ogg'], -1, 2.0, {}),
    'frost_cast':  (['oga/icespells/ice.wav'], -6, 1.2, {}),
    'nova':        (['oga/icespells/coldsnap.wav'], -3, 2.6, {}),
    'nova_big':    ([S1 + 'freeze.wav'], -3, 2.2, {}),
    'shatter':     ([BF + 'bfh1_glass_breaking_*.ogg'], -10, 0.9, {}),
    'zap':         (['oga/sfx_100_v2/sfx100v2_thunder_01.ogg'], -2, 1.6, {'crack': 1.6}),
    'zap_small':   ([RP + 'spell_0*.ogg'], -5, 1.0, {}),
    'roots':       ([BF + 'bfh1_wood_breaking_*.ogg', BF + 'bfh1_rock_falling_0[1-3].ogg'], -5, 1.2, {}),
    # enemies
    'wolf_growl':  (['oga/dog_0/dog/dog-growl.flac', 'oga/dog_0/dog/dog-grumble.flac', S1 + 'dog-growl.ogg'], -8, 1.2, {}),
    'wolf_snarl':  (['oga/dog_0/dog/dog-snarl.flac', S1 + 'wolf_monster_6.mp3'], -5, 1.2, {}),
    'wolf_hurt':   ([C1 + 'hurt_0*.ogg', RP + 'creature_hurt_*.ogg'], -6, 0.6, {}),
    'wolf_die':    ([C2 + 'die_0*.ogg', RP + 'creature_die_*.ogg'], -5, 1.2, {}),
    'howl':        ([C1 + 'howl*.ogg'], -6, 3.0, {}),
    'hawk_screech':([C1 + 'scream_0*.ogg'], -6, 1.0, {}),
    'wings':       (['oga/wings_flap_large/wings_flap_large.ogg'], -10, 2.7, {}),
    'goblin':      (['oga/goblins_0/goblins/goblin-*.wav'], -7, 0.8, {}),
    'throw':       (['oga/swishes/swishes/swish-[7-9].wav'], -8, 0.4, {}),
    'rock_smash':  ([BF + 'bfh1_rock_breaking_*.ogg'], -7, 0.8, {}),
    'crumble':     ([BF + 'bfh1_wood_breaking_*.ogg'], -6, 1.0, {}),
    # world & ui
    'ui_move':     ([K0 + 'select_00[1-3].ogg'], -14, 0.3, {}),
    'ui_ok':       ([K0 + 'confirmation_00[1-2].ogg'], -10, 0.8, {}),
    'ui_back':     ([K0 + 'back_00[1-2].ogg'], -12, 0.4, {}),
    'ui_error':    ([K0 + 'error_00[1-2].ogg'], -12, 0.5, {}),
    'ui_open':     ([K2 + 'bookOpen.ogg'], -10, 0.8, {}),
    'portal':      ([S1 + 'magical_1_0.ogg'], -6, 2.0, {}),
    'owl':         (['oga/birdsCrickets/birdsCrickets/birdNight.wav'], -12, 1.0, {}),
    'drip':        (['oga/water-splash-slime-sfx/bubble_0*.ogg', 'oga/water-splash-slime-sfx/splash_0[1-3].ogg'], -16, 0.6, {}),
    'bird':        (['oga/forest_birds/Forest Birds/Forest Birds [1-9].wav'], -16, 3.0, {}),
}
LOOPS = {   # name: (file, peak dB, seconds)
    'amb_day':    ('oga/forest_birds/Forest Birds/Raw/Forest 1.wav', -14, 24),
    'amb_night':  ('oga/single/crickets_1.mp3', -14, 11),
    'amb_water':  ('oga/sfx_100_v2/sfx100v2_loop_water_01.ogg', -16, 6.3),
    'campfire':   ('oga/single/fire-1.wav', -10, 2.8),
}
# (existing files are overwritten in place)
for name, (pats, pk, mx, opt) in M.items():
    files = sorted(set(sum([glob.glob(os.path.join(A, p)) for p in pats], [])))
    files = [f for f in files if '__MACOSX' not in f][:6]
    if not files: print('MISSING', name, pats); continue
    for i, f in enumerate(files): save(process(load(f), pk, mx, crack=opt.get('crack')), os.path.join(O, f'{name}_{i}.ogg'))
    print(f'{name:14s} {len(files)}')
for name, (f, pk, sec) in LOOPS.items():
    save(process(load(os.path.join(A, f)), pk, sec, loop=True), os.path.join(O, f'loop_{name}.ogg'))
    print('loop', name)
