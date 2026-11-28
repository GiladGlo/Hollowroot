# Retarget Quaternius Universal Animation Library (Godot "DEF-" rig) onto the Universal Base Characters / Outfits rig
# (Unreal-style names). Both rigs rest in a T-pose with matching proportions, so each mapped bone gets the source's
# world-space rotation change from rest applied to its own rest rotation; positions come from the target's bone lengths.
# Output: assets/hero/hero_anims.bin  (world-space TRS per bone per frame, the layout raylib's ModelAnimation wants)
import sys, struct, numpy as np
sys.path.insert(0, sys.path[0])
from gltfio import *

B = '../../art/models/src/'
S = Gltf(B + 'Animation Library[Standard]/Godot/AnimationLibrary_Godot_Standard.glb')
T = Gltf(B + 'Modular Character Outfits - Fantasy[Standard]/Exports/glTF (Godot-Unreal)/Outfits/Male_Ranger.gltf')
OUT = sys.argv[1] if len(sys.argv) > 1 else '../../assets/hero/hero_anims.bin'
FPS = 30.0

MAP = {'root': 'root', 'DEF-hips': 'pelvis', 'DEF-spine.001': 'spine_01', 'DEF-spine.002': 'spine_02', 'DEF-spine.003': 'spine_03',
       'DEF-neck': 'neck_01', 'DEF-head': 'Head'}
for sd, td in (('L', 'l'), ('R', 'r')):
    MAP.update({f'DEF-shoulder.{sd}': f'clavicle_{td}', f'DEF-upper_arm.{sd}': f'upperarm_{td}', f'DEF-forearm.{sd}': f'lowerarm_{td}',
                f'DEF-hand.{sd}': f'hand_{td}', f'DEF-thigh.{sd}': f'thigh_{td}', f'DEF-shin.{sd}': f'calf_{td}', f'DEF-foot.{sd}': f'foot_{td}',
                f'DEF-toe.{sd}': f'ball_{td}'})
    for f in ('index', 'middle', 'pinky', 'ring'):
        for k in (1, 2, 3): MAP[f'DEF-f_{f}.0{k}.{sd}'] = f'{f}_0{k}_{td}'
    for k in (1, 2, 3): MAP[f'DEF-thumb.0{k}.{sd}'] = f'thumb_0{k}_{td}'

sname = {n.get('name'): i for i, n in enumerate(S.nodes)}
tname = {n.get('name'): i for i, n in enumerate(T.nodes)}
tj = T.j['skins'][0]['joints']                                   # target bone order = raylib bone order
inv_map = {v: k for k, v in MAP.items()}

def worlds(G, local):
    W = {}
    def w(i):
        if i in W: return W[i]
        m = trs_to_mat(*local.get(i, G.trs(i)))
        W[i] = (w(G.parent[i]) @ m) if i in G.parent else m
        return W[i]
    for i in range(len(G.nodes)): w(i)
    return W

WS0 = worlds(S, {})
WT0 = worlds(T, {})
rotS0 = {i: mat_to_trs(m)[1] for i, m in WS0.items()}
rotT0 = {i: mat_to_trs(m)[1] for i, m in WT0.items()}
hips0 = WS0[sname['DEF-hips']][:3, 3]
pel0 = WT0[tname['pelvis']][:3, 3]
ratio = pel0[1] / hips0[1]

def sample(anim, t):
    loc = {}
    for ch in anim['channels']:
        node = ch['target'].get('node'); path = ch['target']['path']
        if node is None or path not in ('translation', 'rotation', 'scale'): continue
        smp = anim['samplers'][ch['sampler']]
        ti = S.acc(smp['input'])[:, 0]; vo = S.acc(smp['output'])
        if t <= ti[0]: v = vo[0]
        elif t >= ti[-1]: v = vo[-1]
        else:
            k = int(np.searchsorted(ti, t)) - 1; u = (t - ti[k]) / (ti[k + 1] - ti[k])
            v = qslerp(vo[k], vo[k + 1], u) if path == 'rotation' else vo[k] + (vo[k + 1] - vo[k]) * u
        tr = list(loc.get(node, S.trs(node)))
        tr[{'translation': 0, 'rotation': 1, 'scale': 2}[path]] = np.array(v, float)
        loc[node] = tuple(tr)
    return loc

order = []                                                       # target joints, parents before children
seen = set(tj)
def visit(i):
    if i in seen and i not in order:
        order.append(i)
    for c in T.nodes[i].get('children', []): visit(c)
roots = [i for i in tj if T.parent.get(i) not in seen]
for r in roots: visit(r)

anims = S.j['animations']
with open(OUT, 'wb') as f:
    f.write(b'HRA1'); f.write(struct.pack('<ii', len(tj), len(anims)))
    for i in tj: f.write(T.nodes[i]['name'].encode()[:31].ljust(32, b'\0'))
    for a in anims:
        dur = max(S.acc(s['input'])[-1, 0] for s in a['samplers'])
        n = max(2, int(round(dur * FPS)) + 1)
        f.write(a['name'].encode()[:31].ljust(32, b'\0')); f.write(struct.pack('<if', n, FPS))
        for fr in range(n):
            WS = worlds(S, sample(a, min(fr / FPS, dur)))
            R, P = {}, {}
            for b in order:
                nm = T.nodes[b]['name']; par = T.parent.get(b)
                lt, lr, ls = T.trs(b)
                if nm in inv_map and inv_map[nm] in sname and nm != 'root':
                    s = sname[inv_map[nm]]
                    R[b] = qnorm(qmul(qmul(mat_to_trs(WS[s])[1], qinv(rotS0[s])), rotT0[b]))
                else:
                    R[b] = qnorm(qmul(R[par], lr)) if par in R else rotT0[b]
                if nm == 'pelvis':
                    d = WS[sname['DEF-hips']][:3, 3] - hips0
                    P[b] = pel0 + d * ratio
                elif par in R:
                    P[b] = P[par] + qrot(R[par], lt)
                else:
                    P[b] = WT0[b][:3, 3]
            for b in tj:
                f.write(struct.pack('<10f', *P[b], *R[b], 1.0, 1.0, 1.0))
        print(f'{a["name"]:28s} {n:4d} frames')
print('wrote', OUT)
