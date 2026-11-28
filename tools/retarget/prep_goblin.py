# Goblin built from the hero's own base body: the Peasant outfit + the base head, re-coloured (green skin, yellow
# eyes, grubby clothes). Same skeleton as the hero, so it uses hero_anims.bin.  Run from tools/retarget.
import json, zipfile, os, shutil
D = '../../assets/hero/'
Z = '../../art/models/outfits.zip'
P = 'Modular Character Outfits - Fantasy[Standard]/Exports/glTF (Godot-Unreal)/Outfits/'
z = zipfile.ZipFile(Z)
for f in ('Male_Peasant.gltf', 'Male_Peasant.bin', 'T_Peasant_BaseColor.png'):
    open(D + f, 'wb').write(z.read(P + f))

def strip_maps(j):
    for m in j.get('materials', []):
        m.pop('normalTexture', None); m.pop('occlusionTexture', None)
        m.get('pbrMetallicRoughness', {}).pop('metallicRoughnessTexture', None)
def tint(j, name, rgb):
    for m in j['materials']:
        if m['name'] == name: m.setdefault('pbrMetallicRoughness', {})['baseColorFactor'] = list(rgb) + [1.0]

j = json.load(open(D + 'Male_Peasant.gltf')); strip_maps(j)
print('body materials', [m['name'] for m in j['materials']])
tint(j, 'MI_Regular_Male', (0.50, 0.78, 0.30))        # green skin
tint(j, 'MI_Peasant', (0.72, 0.62, 0.50))             # grubby, darker clothes
json.dump(j, open(D + 'Goblin_Body.gltf', 'w'))
j = json.load(open(D + 'Hero_Head.gltf'))
tint(j, 'MI_Superhero_Male', (0.50, 0.80, 0.30))
tint(j, 'MI_Hair_1', (0.20, 0.16, 0.10))               # dark brows
tint(j, 'MI_Eyes', (1.00, 0.85, 0.25))                 # yellow eyes
json.dump(j, open(D + 'Goblin_Head.gltf', 'w'))
print('ok')
