"""Retarget the King heavy-slash GLB onto the existing hero skeleton (HRA1)."""
import os, sys, struct
# This directory contains inspect.py; load numpy before adding it to sys.path.
script_dir = os.path.dirname(os.path.abspath(__file__))
sys.path = [p for p in sys.path if os.path.abspath(p or os.getcwd()) != script_dir]
import numpy as np
sys.path.insert(0, script_dir)
from gltfio import Gltf, trs_to_mat, mat_to_trs, qnorm, qmul, qinv, qrot, qslerp

root = os.path.abspath(os.path.join(script_dir, '..', '..'))
source = Gltf(os.path.join(root, 'art/king-animation/sword-heavy-slash-a-inplace.glb'))
library = Gltf(os.path.join(root, 'art/king-animation/UAL2_Standard.glb'))
target = Gltf(os.path.join(root, 'assets/hero/Male_Ranger_game.gltf'))
output = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'assets/hero/king_heavy_anims.bin')
fps = 30.0

def worlds(g, local):
    cache = {}
    def world(i):
        if i not in cache:
            m = trs_to_mat(*local.get(i, g.trs(i)))
            cache[i] = world(g.parent[i]) @ m if i in g.parent else m
        return cache[i]
    for i in range(len(g.nodes)): world(i)
    return cache

def sample(g, anim, t):
    loc = {}
    for channel in anim['channels']:
        i = channel['target'].get('node'); path = channel['target']['path']
        if i is None or path not in ('translation', 'rotation', 'scale'): continue
        sampler = anim['samplers'][channel['sampler']]
        if sampler.get('interpolation', 'LINEAR') != 'LINEAR': raise ValueError('Unsupported interpolation')
        times = g.acc(sampler['input'])[:, 0]; values = g.acc(sampler['output'])
        if t <= times[0]: v = values[0]
        elif t >= times[-1]: v = values[-1]
        else:
            k = int(np.searchsorted(times, t)) - 1; u = (t-times[k])/(times[k+1]-times[k])
            v = qslerp(values[k], values[k+1], u) if path == 'rotation' else values[k] + (values[k+1]-values[k])*u
        tr = list(loc.get(i, g.trs(i))); tr[{'translation':0, 'rotation':1, 'scale':2}[path]] = np.array(v,float); loc[i] = tuple(tr)
    return loc

joints = target.j['skins'][0]['joints']
t0 = worlds(target, {})
clips = [(source, source.j['animations'][0], 'King_Heavy_Slash')]
for original, name in [('TreeChopping_Loop','King_Overhead'),('Sword_Dash','King_Lunge')]:
    clip = next(a for a in library.j['animations'] if a.get('name') == original)
    clips.append((library,clip,name))
with open(output,'wb') as out:
    out.write(b'HRA1'); out.write(struct.pack('<ii',len(joints),len(clips)))
    for i in joints: out.write(target.nodes[i]['name'].encode()[:31].ljust(32,b'\0'))
    for g, a, clip_name in clips:
        names = {n.get('name'): i for i,n in enumerate(g.nodes)}
        duration = max(g.acc(s['input'])[-1,0] for s in a['samplers'])
        frames = max(2, int(round(duration*fps))+1)
        out.write(clip_name.encode()[:31].ljust(32,b'\0')); out.write(struct.pack('<if',frames,fps))
        for frame in range(frames):
            sw = worlds(g,sample(g,a,min(frame/fps,duration)))
            for b in joints:
                name=target.nodes[b]['name']; matrix=sw[names[name]] if name in names else t0[b]
                pos, rot, scale=mat_to_trs(matrix)
                out.write(struct.pack('<10f',*pos,*rot,1.,1.,1.))
        print(f'{clip_name}: {frames} frames')
print('Wrote', output)
