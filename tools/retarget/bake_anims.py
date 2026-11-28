# Bake a skinned glTF/GLB's own clips to world-space (scene-space) TRS per bone per frame, in skin-joint order
# (= raylib bone order), the same 'HRA1' layout as hero_anims.bin. raylib's own glTF clip loader drops the armature's
# parent transform (scale 100 on Quaternius/Blender exports), which collapses the mesh; this avoids that.
# usage: python3 bake_anims.py in.glb out.bin [fps]
import sys, struct, numpy as np
from gltfio import Gltf, trs_to_mat, mat_to_trs, qslerp
src, out = sys.argv[1], sys.argv[2]
FPS = float(sys.argv[3]) if len(sys.argv) > 3 else 30.0
G = Gltf(src)
tj = G.j['skins'][0]['joints']

def worlds(local):
    W = {}
    def w(i):
        if i in W: return W[i]
        m = trs_to_mat(*local.get(i, G.trs(i)))
        W[i] = (w(G.parent[i]) @ m) if i in G.parent else m
        return W[i]
    for i in range(len(G.nodes)): w(i)
    return W

def sample(anim, t):
    loc = {}
    for ch in anim['channels']:
        node = ch['target'].get('node'); path = ch['target']['path']
        if node is None or path not in ('translation', 'rotation', 'scale'): continue
        smp = anim['samplers'][ch['sampler']]
        ti = G.acc(smp['input'])[:, 0]; vo = G.acc(smp['output'])
        if t <= ti[0]: v = vo[0]
        elif t >= ti[-1]: v = vo[-1]
        else:
            k = int(np.searchsorted(ti, t)) - 1; u = (t - ti[k]) / (ti[k + 1] - ti[k])
            v = qslerp(vo[k], vo[k + 1], u) if path == 'rotation' else vo[k] + (vo[k + 1] - vo[k]) * u
        tr = list(loc.get(node, G.trs(node)))
        tr[{'translation': 0, 'rotation': 1, 'scale': 2}[path]] = np.array(v, float)
        loc[node] = tuple(tr)
    return loc

anims = [a for a in G.j.get('animations', []) if not ('|' in a['name'] and any(b['name'] == a['name'].split('|')[-1] for b in G.j['animations']))]
with open(out, 'wb') as f:
    f.write(b'HRA1'); f.write(struct.pack('<ii', len(tj), len(anims)))
    for i in tj: f.write(G.nodes[i].get('name', '').encode()[:31].ljust(32, b'\0'))
    for a in anims:
        dur = max(G.acc(s['input'])[-1, 0] for s in a['samplers'])
        n = max(2, int(round(dur * FPS)) + 1)
        name = a['name'].split('|')[-1]
        f.write(name.encode()[:31].ljust(32, b'\0')); f.write(struct.pack('<if', n, FPS))
        for fr in range(n):
            W = worlds(sample(a, min(fr / FPS, dur)))
            for b in tj:
                t, r, s = mat_to_trs(W[b])
                f.write(struct.pack('<10f', *t, *r, *s))
        print(f'{name:24s} {n:4d} frames')
print('wrote', out)
