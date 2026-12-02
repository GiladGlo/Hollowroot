# Hollowroot — gear icon prompt pack (ChatGPT)

The game loads `assets/icons/<slot>_<tier>.png` (tier 0 = depths 1-3, 1 = depths 4-6, 2 = depths 7+). Claude's code-drawn set (tools/icons/make_item_icons.py) is already there; any file you replace with ChatGPT art is used instead after the next build (build.bat copies assets/icons to release).

## How to generate
1. Paste the STYLE block once, then one ITEM line per image (or ask for a 3x1 sheet per slot and cut it).
2. Save as PNG with a transparent background, square, at least 256 px (the game scales down). Keep the item centred and filling ~90% of the square, no frame, no text, no shadow box.
3. Name exactly as listed (e.g. `sword_0.png`) and drop into `D:\MyGames\Hollowroot\assets\icons\`, then ask Claude to build (or run build.bat).

## STYLE (paste first)
Hand-painted fantasy RPG inventory icon, in the painted style of Hollow Knight / Ori and the Blind Forest, soft brush texture with clean dark outline, warm light from the top-left, rich but slightly muted forest colours, single object, centred, three-quarter view, transparent background, no text, no border, no drop shadow, readable at small size.

## ITEMS
| File | Item |
|---|---|
| sword_0.png | Short iron shortsword, worn leather-wrapped grip, plain iron crossguard, round pommel, blade pointing to the top-right |
| sword_1.png | Steel longsword with a fuller, brass crossguard, wire-wrapped grip, blade pointing to the top-right |
| sword_2.png | Dark-steel runeblade with faint glowing cyan runes along the blade, ornate gold crossguard with a red gem, pointing to the top-right |
| bow_0.png | Simple wooden shortbow with a plain string, light wood, arrow nocked |
| bow_1.png | Dark-wood recurve hunting bow, leather grip wrap, iron bands, arrow nocked |
| bow_2.png | Large recurve warbow of dark wood with carved bone tips, gold bands and a green leather grip, red-fletched arrow nocked |
| helm_0.png | Brown leather cap with ear flaps and stitching |
| helm_1.png | Iron nasal helm, riveted band, central ridge, cheek guards |
| helm_2.png | Closed steel great helm with eye slit, gold trim and a red plume |
| armor_0.png | Quilted padded vest in tan cloth with a leather belt |
| armor_1.png | Chainmail shirt with a leather belt and steel buckle |
| armor_2.png | Steel scale mail with gold pauldrons and a blue gem brooch |
| gloves_0.png | Brown leather glove with a stitched cuff |
| gloves_1.png | Leather glove with bracers: steel bands and a brass stud |
| gloves_2.png | Steel plate gauntlet with gold cuff and knuckle spikes |
| boots_0.png | Soft brown leather boot with laces |
| boots_1.png | Dark leather ranger boot with folded cuff and two buckled straps |
| boots_2.png | Steel plate greave-boot with a knee cop and gold trim |
| ring_0.png | Plain copper ring with a small engraved plate |
| ring_1.png | Silver band with a small blue gem in four prongs |
| ring_2.png | Gold signet ring with a large red gem in six prongs |
| amulet_0.png | Bone tooth charm on a leather cord with wooden beads |
| amulet_1.png | Silver chain with a round silver pendant holding a blue gem |
| amulet_2.png | Ornate gold talisman with pearls and a glowing green gem, on a gold chain |

Tip: legendaries reuse the tier-2 art with an orange glow added by the game, so no separate legendary icons are needed.
