# Prepare hero models for the game: head-only copy of the base body (the outfit covers the rest), and strip texture
# maps the game's shaders don't use (normal / ORM / roughness) so loading stays fast.
import json, struct, sys, os, numpy as np
sys.path.insert(0, sys.path[0])
from gltfio import Gltf
D = '../../assets/hero/'

def strip_maps(j):
    for m in j.get('materials', []):
        m.pop('normalTexture', None); m.pop('occlusionTexture', None)
        m.get('pbrMetallicRoughness', {}).pop('metallicRoughnessTexture', None)

# head-only body
G = Gltf(D + 'Superhero_Male_FullBody.gltf'); j = G.j
extra = bytearray()
for m in j['meshes']:
    if m['name'] != 'Sphere.005_Retopology.004': continue
    p = m['primitives'][0]
    pos = G.acc(p['attributes']['POSITION']); idx = G.acc(p['indices']).reshape(-1, 3).astype(np.uint32)
    keep = idx[(pos[idx][:, :, 1] > 1.52).all(axis=1)]
    data = keep.astype(np.uint32).tobytes()
    j['bufferViews'].append({'buffer': 1, 'byteOffset': len(extra), 'byteLength': len(data), 'target': 34963})
    extra += data
    j['accessors'].append({'bufferView': len(j['bufferViews']) - 1, 'componentType': 5125, 'count': int(keep.size), 'type': 'SCALAR'})
    p['indices'] = len(j['accessors']) - 1
    print('head tris', len(keep), 'of', len(idx))
j['buffers'].append({'uri': 'Hero_Head_extra.bin', 'byteLength': len(extra)})
open(D + 'Hero_Head_extra.bin', 'wb').write(bytes(extra))
strip_maps(j)
json.dump(j, open(D + 'Hero_Head.gltf', 'w'))
for f in ('Male_Ranger.gltf', 'Hair_Beard.gltf'):
    jj = json.load(open(D + f)); strip_maps(jj); json.dump(jj, open(D + f.replace('.gltf', '_game.gltf'), 'w'))
print('ok')
