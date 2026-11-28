import sys, numpy as np
sys.path.insert(0, sys.path[0])
from gltfio import *
B = '../../art/models/src/'
S = Gltf(B + 'Animation Library[Standard]/Godot/AnimationLibrary_Godot_Standard.glb')
T = Gltf(B + 'Modular Character Outfits - Fantasy[Standard]/Exports/glTF (Godot-Unreal)/Outfits/Male_Ranger.gltf')
def world(G, local):          # local: dict node -> trs ; returns dict node -> 4x4
    W = {}
    def w(i):
        if i in W: return W[i]
        m = trs_to_mat(*local.get(i, G.trs(i)))
        W[i] = (w(G.parent[i]) @ m) if i in G.parent else m
        return W[i]
    for i in range(len(G.nodes)): w(i)
    return W
def byname(G): return {n.get('name'): i for i, n in enumerate(G.nodes)}
sn, tn = byname(S), byname(T)
WS, WT = world(S, {}), world(T, {})
for a, b in [('DEF-upper_arm.L', 'upperarm_l'), ('DEF-thigh.L', 'thigh_l'), ('DEF-hips', 'pelvis'), ('DEF-head', 'Head')]:
    ca = {'DEF-upper_arm.L': 'DEF-forearm.L', 'DEF-thigh.L': 'DEF-shin.L', 'DEF-hips': 'DEF-spine.001', 'DEF-head': None}[a]
    cb = {'upperarm_l': 'lowerarm_l', 'thigh_l': 'calf_l', 'pelvis': 'spine_01', 'Head': None}[b]
    pa, pb = WS[sn[a]][:3, 3], WT[tn[b]][:3, 3]
    print(a, 'pos', np.round(pa, 3), ' | ', b, 'pos', np.round(pb, 3))
    if ca: print('   dirS', np.round((WS[sn[ca]][:3,3]-pa)/np.linalg.norm(WS[sn[ca]][:3,3]-pa), 2), ' dirT', np.round((WT[tn[cb]][:3,3]-pb)/np.linalg.norm(WT[tn[cb]][:3,3]-pb), 2))
# chain above skeleton roots
for G, nm in [(S, 'root'), (T, 'root')]:
    i = byname(G)[nm]; chain = []
    while i in G.parent: i = G.parent[i]; chain.append((G.nodes[i].get('name'), G.trs(i)))
    print('above root:', [(c[0], np.round(c[1][1], 3), np.round(c[1][2], 3)) for c in chain])
# animation sampler info
a = S.j['animations'][0]; print('anim0', a['name'], 'channels', len(a['channels']), 'interp', set(s.get('interpolation', 'LINEAR') for s in a['samplers']))
