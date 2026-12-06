// Hollowroot - M1 RPG core screens: gear (I) and skill tree (K) tabs of the character screen
#include "GameInternal.h"

using namespace items;

namespace {
const Color GEAR_GOLD = { 214, 176, 104, 255 }, GOLD_DIM = { 120, 96, 60, 255 }, TEXT = { 226, 222, 210, 255 }, MUTE = { 150, 146, 150, 255 };
const Color BRANCH_COL[3] = { { 235, 110, 90, 255 }, { 120, 220, 120, 255 }, { 120, 170, 255, 255 } };
std::string FitRow(std::string text,int width) {
    if(ui::Measure(text.c_str(),10)<=width)return text;
    while(!text.empty() && ui::Measure((text+"...").c_str(),10)>width)text.pop_back();
    return text+"...";
}
struct DetailLine { std::string text; Color color; int indent; };
std::vector<DetailLine> ItemDetail(const Item& item,const Item* equipped,int width) {
    std::vector<DetailLine> out;
    auto add=[&](const std::string& text,Color color,int indent=0) {
        std::string line;
        for(size_t pos=0;pos<text.size();) {
            auto end=text.find(' ',pos);
            auto word=text.substr(pos,end-pos);
            if(!line.empty() && ui::Measure((line+" "+word).c_str(),10)>width-indent) {
                out.push_back({line,color,indent}); line.clear();
            }
            if(!line.empty())line+=" ";
            line+=word;
            if(end==std::string::npos)break;
            pos=end+1;
        }
        if(!line.empty())out.push_back({line,color,indent});
    };
    if(item.Empty()){add("nothing",MUTE);return out;}
    add(Name(item),RarityColor(item.rarity));
    add(TextFormat("%s %s, item level %d",RarityName(item.rarity),SlotName(item.slot),item.ilvl),MUTE);
    for(auto& text:Lines(item)){
        bool power=text.starts_with("* ");
        add(power?text.substr(2):text,power?Color{255,160,80,255}:TEXT,power?0:4);
    }
    if(equipped) {
        float d=Score(item)-Score(*equipped);
        add(equipped->Empty()?"Empty slot":d>1?"Better than equipped":d< -1?"Weaker than equipped":"Similar to equipped",
            equipped->Empty() || d>1?Color{130,235,140,255}:d< -1?Color{235,120,110,255}:MUTE);
    }
    return out;
}
Rectangle GearPageButton(){return {(float)CP_X+502,(float)CP_Y+CP_H-46,58,18};}
// draws word-wrapped text, returns the height used
int Wrap(const std::string& s, int x, int y, int w, Color c) {
    std::string line, word; int h = 0;
    auto Flush = [&]() { if (!line.empty()) { ui::Text(line.c_str(), x, y + h, 10, c); h += 12; line.clear(); } };
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == ' ') {
            std::string t = line.empty() ? word : line + " " + word;
            if (ui::Measure(t.c_str(), 10) > w && !line.empty()) { Flush(); line = word; } else line = t;
            word.clear();
        } else word += s[i];
    }
    Flush();
    return h;
}
void Section(const char* t, float x, float y, float w) {
    ui::Text(t, (int)x, (int)y, 10, GEAR_GOLD);
    float tx = x + ui::Measure(t, 10) + 6;
    DrawLineEx({ tx, y + 5 }, { x + w, y + 5 }, 1, GOLD_DIM);
}
// painted icons: assets/icons/<slot>_<tier>.png (tools/icons/make_item_icons.py, or ChatGPT art with the same names)
Texture2D gIcon[NGEAR][3] = {};
bool gIconTried = false;
void LoadIcons() {
    if (gIconTried) return;
    gIconTried = true;
    static const char* names[NGEAR] = { "sword", "bow", "helm", "armor", "gloves", "boots", "ring", "amulet" };
    for (int s = 0; s < NGEAR; ++s)
        for (int t = 0; t < 3; ++t)
            for (std::string b : { std::string(GetApplicationDirectory()) + "assets/icons/", std::string("assets/icons/") }) {
                std::string f = b + TextFormat("%s_%d.png", names[s], t);
                if (!FileExists(f.c_str())) continue;
                gIcon[s][t] = LoadTexture(f.c_str());
                GenTextureMipmaps(&gIcon[s][t]);
                SetTextureFilter(gIcon[s][t], TEXTURE_FILTER_TRILINEAR);
                break;
            }
}
// draws the gear art centred at (cx, cy) in a box of `size`; falls back to the vector icon when the png is missing
void GearArt(int slot, int tier, float cx, float cy, float size, Color tint, Color fallback) {
    LoadIcons();
    const Texture2D& t = gIcon[slot][tier];
    if (t.id) DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height }, { cx - size / 2, cy - size / 2, size, size }, { 0, 0 }, 0, tint);
    else DrawIcon(slot, cx, cy, size * 0.75f, fallback);
}
void Cell(Rectangle r, const Item& it, bool hov, bool sel, int emptySlot) {
    const Color rc = it.Empty() ? Color{ 70, 68, 78, 255 } : RarityColor(it.rarity);
    DrawRectangleRec(r, { 30, 28, 38, 255 });
    if (!it.Empty()) DrawRectangleGradientV((int)r.x, (int)r.y, (int)r.width, (int)r.height, { rc.r, rc.g, rc.b, (unsigned char)(hov ? 70 : 38) }, { rc.r, rc.g, rc.b, 0 });
    DrawRectangleLinesEx(r, hov || sel ? 1.5f : 1.0f, hov || sel ? rc : Color{ (unsigned char)(rc.r / 2), (unsigned char)(rc.g / 2), (unsigned char)(rc.b / 2), 255 });
    const float s = std::min(r.width, r.height) - 4;
    const float cx = r.x + r.height / 2, cy = r.y + r.height / 2;
    if (!it.Empty()) {
        if (it.rarity >= R_RARE) DrawCircleGradient((int)cx, (int)cy, s * 0.55f, { rc.r, rc.g, rc.b, (unsigned char)(it.Legendary() ? 120 : 80) }, { rc.r, rc.g, rc.b, 0 });
        GearArt(it.slot, it.ArtTier(), cx, cy, s, WHITE, rc);
    }
    else if (emptySlot >= 0) GearArt(emptySlot, 0, cx, cy, s, { 0, 0, 0, 90 }, { 70, 68, 78, 255 });   // dark silhouette
}
} // namespace

void Game::UpdateGearTab() {
    const int previousSelection=gearSel;
    const Vector2 m = VMouse();
    static Vector2 lastM{};
    const bool moved = std::fabs(m.x - lastM.x) + std::fabs(m.y - lastM.y) > 0.5f;
    lastM = m;
    int hov = -1;
    for (int s = 0; s < NGEAR; ++s) if (CheckCollisionPointRec(m, GearRow(s))) hov = s;
    for (int i = 0; i < NBAG; ++i) if (CheckCollisionPointRec(m, BagCell(i))) hov = NGEAR + i;
    if (moved && hov >= 0) gearSel = hov;
    if (gearSel < 0) gearSel = NGEAR;
    // keys: W/S or arrows move in the list, A/D between list and bag, Enter / E equip or unequip, X salvage
    const bool inBag = gearSel >= NGEAR;
    if ((IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) && !inBag) gearSel = std::min(NGEAR - 1, gearSel + 1);
    if ((IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) && !inBag) gearSel = std::max(0, gearSel - 1);
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) gearSel = inBag ? std::min(NGEAR + NBAG - 1, gearSel + 1) : NGEAR;
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) gearSel = inBag ? (gearSel == NGEAR ? 0 : gearSel - 1) : gearSel;
    // mouse: a click only selects; double-click or right-click equips / takes off; the buttons under the tooltip do the same
    static double lastClickT = -1; static int lastClick = -1;
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT), rclick = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && hov >= 0;
    bool act = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_E), salvage = IsKeyPressed(KEY_X) || IsKeyPressed(KEY_DELETE);
    if (click && hov >= 0) {
        const bool dbl = hov == lastClick && GetTime() - lastClickT < 0.35;
        gearSel = hov; lastClick = hov; lastClickT = dbl ? -1 : GetTime();
        if (dbl) act = true; else SfxUi("ui_move", 0.4f);
    }
    if (rclick) { gearSel = hov; act = true; }
    const bool hasItem = gearSel >= NGEAR ? !pl.bag[gearSel - NGEAR].Empty() : gearSel >= 0 && !pl.gear[gearSel].Empty();
    if (click && hov < 0 && hasItem) {
        if (CheckCollisionPointRec(m, GearBtn(0))) act = true;
        if (CheckCollisionPointRec(m, GearBtn(1)) && gearSel >= NGEAR) salvage = true;
    }
    if(gearSel!=previousSelection || act || salvage) gearDetailPage=0;
    else if(gearDetailPages>1 && (IsKeyPressed(KEY_PAGE_DOWN) || (click && CheckCollisionPointRec(m,GearPageButton()))))
        gearDetailPage=(gearDetailPage+1)%gearDetailPages;
    if (act) { if (gearSel >= NGEAR) EquipFromBag(gearSel - NGEAR); else Unequip(gearSel); }
    else if (salvage && gearSel >= NGEAR) Salvage(gearSel - NGEAR);
}

void Game::DrawGearTab() {
    gearDetailPages=1;
    // ---- equipped
    Section("EQUIPPED", (float)CP_X + 12, (float)CP_Y + 40, 252);
    for (int s = 0; s < NGEAR; ++s) {
        const Rectangle r = GearRow(s);
        const Item& it = pl.gear[s];
        const bool sel = gearSel == s;
        Rectangle row = { r.x, r.y + 6, r.width, r.height };
        if (sel) DrawRectangleRec(row, { 60, 50, 34, 120 });
        Cell({ row.x, row.y, 26, 26 }, it, sel, sel, s);
        ui::Text(SlotName(s), (int)row.x + 32, (int)row.y + 2, 10, MUTE);
        if (it.Empty()) ui::Text(s == SL_SWORD ? "your old sword" : s == SL_BOW ? "your old bow" : "-", (int)row.x + 32, (int)row.y + 14, 10, { 100, 98, 108, 255 });
        else {
            std::string n = FitRow(Name(it),(int)row.width-36);
            ui::Text(n.c_str(), (int)row.x + 32, (int)row.y + 14, 10, RarityColor(it.rarity));
            std::vector<std::string> ls = Lines(it);
            if (!ls.empty() && ls[0][0] != '*') {
                auto stat=FitRow(ls[0],(int)row.width-44-ui::Measure(SlotName(s),10));
                ui::Text(stat.c_str(),(int)(row.x+row.width)-ui::Measure(stat.c_str(),10)-4,(int)row.y+2,10,TEXT);
            }
        }
    }
    // ---- bag
    const float BX = (float)CP_X + 278, BW = (float)CP_X + CP_W - 12 - BX;
    Section("BAG", BX, (float)CP_Y + 40, BW);
    for (int i = 0; i < NBAG; ++i) {
        Cell(BagCell(i), pl.bag[i], gearSel == NGEAR + i, gearSel == NGEAR + i, -1);
        if (!pl.bag[i].Empty() && Score(pl.bag[i]) > Score(pl.gear[pl.bag[i].slot]) + 1) {   // upgrade arrow
            Rectangle r = BagCell(i);
            DrawTriangle({ r.x + r.width - 7, r.y + 3 }, { r.x + r.width - 11, r.y + 10 }, { r.x + r.width - 3, r.y + 10 }, { 130, 235, 140, 255 });
        }
    }
    // ---- codex of legendaries
    int found = 0; for (int k = 0; k < NGEAR; ++k) found += (codex >> k) & 1;
    ui::Text(TextFormat("LEGENDARIES FOUND  %d / %d", found, NGEAR), (int)BX, CP_Y + 110, 10, GEAR_GOLD);
    for (int k = 0; k < NGEAR; ++k) {
        const bool got = (codex >> k) & 1;
        if (got) DrawCircleGradient((int)(BX + 170 + k * 14), CP_Y + 115, 8, { 255, 130, 40, 110 }, { 255, 130, 40, 0 });
        GearArt(k, 2, BX + 170 + k * 14, CP_Y + 115, 14, got ? WHITE : Color{ 0, 0, 0, 120 }, got ? RarityColor(R_LEGEND) : Color{ 64, 60, 70, 255 });
    }
    // ---- tooltip (+ the equipped piece to compare)
    DrawLineEx({ BX, (float)CP_Y + 128 }, { BX + BW, (float)CP_Y + 128 }, 1, { 60, 52, 44, 255 });
    const Item* sel = gearSel >= NGEAR ? &pl.bag[gearSel - NGEAR] : gearSel >= 0 ? &pl.gear[gearSel] : nullptr;
    const float TY = (float)CP_Y + 136, HW = (BW - 12) / 2;
    if (sel && !sel->Empty()) {
        const bool fromBag = gearSel >= NGEAR;
        ui::Text(fromBag ? "SELECTED" : "EQUIPPED", (int)BX, (int)TY, 10, GOLD_DIM);
        const auto selected=ItemDetail(*sel,fromBag?&pl.gear[sel->slot]:nullptr,(int)(fromBag?HW:BW));
        const auto equipped=fromBag?ItemDetail(pl.gear[sel->slot],nullptr,(int)HW):std::vector<DetailLine>{};
        const int perPage=(int)(GearBtn(0).y-4-(TY+14))/12;
        gearDetailPages=((int)std::max(selected.size(),equipped.size())+perPage-1)/perPage;
        gearDetailPage=std::clamp(gearDetailPage,0,gearDetailPages-1);
        auto drawLines=[&](const auto& lines,float x){
            for(int j=0;j<perPage;++j){
                int i=gearDetailPage*perPage+j;
                if(i>=(int)lines.size())break;
                ui::Text(lines[i].text.c_str(),(int)x+lines[i].indent,(int)TY+14+12*j,10,lines[i].color);
            }
        };
        drawLines(selected,BX);
        if(gearDetailPages>1){
            Rectangle b=GearPageButton();
            DrawRectangleLinesEx(b,1,GOLD_DIM);
            ui::Text(TextFormat("%d/%d >",gearDetailPage+1,gearDetailPages),(int)b.x+8,(int)b.y+4,10,GEAR_GOLD);
        }
        if (fromBag) {
            DrawLineEx({ BX + HW + 6, TY }, { BX + HW + 6, (float)CP_Y + CP_H - 28 }, 1, { 60, 52, 44, 255 });
            ui::Text("EQUIPPED NOW", (int)(BX + HW + 12), (int)TY, 10, GOLD_DIM);
            drawLines(equipped,BX+HW+12);
        }
        const Vector2 mm = VMouse();
        auto Btn = [&](int k, const char* key, const char* label, Color c) {
            const Rectangle b = GearBtn(k);
            const bool hv = CheckCollisionPointRec(mm, b);
            DrawRectangleRounded(b, 0.3f, 6, hv ? Color{ (unsigned char)(c.r / 3), (unsigned char)(c.g / 3), (unsigned char)(c.b / 3), 255 } : Color{ 36, 34, 42, 255 });
            DrawRectangleRoundedLinesEx(b, 0.3f, 6, 1, c);
            KeyCap(b.x + 3, b.y + 2.5f, key, true);
            ui::Text(label, (int)b.x + 22, (int)b.y + 5, 10, c);
        };
        Btn(0, "E", fromBag ? "EQUIP" : "TAKE OFF", { 130, 235, 140, 255 });
        if (fromBag) Btn(1, "X", "SALVAGE", { 235, 150, 110, 255 });
    } else {
        int h = Wrap("Gear drops from enemies (more from elites and heavies), the fallen adventurer and treetop nests. It lasts until you fall: salvage spares into ember shards to forge your weapons.", (int)BX, (int)TY, (int)BW, MUTE);
        static const char* rn[NRARITY] = { "Common", "Magic: 1 affix", "Rare: 2-3 affixes", "Legendary: a power" };
        for (int r = 0; r < NRARITY; ++r) {                       // one line per rarity, colour swatch in front
            const int y = (int)TY + h + 10 + r * 15;
            DrawRectangle((int)BX, y + 2, 14, 6, RarityColor(r));
            ui::Text(rn[r], (int)BX + 22, y, 10, RarityColor(r));
        }
    }
}

void Game::UpdateSkillTab() {
    const Vector2 m = VMouse();
    static Vector2 lastM{};
    const bool moved = std::fabs(m.x - lastM.x) + std::fabs(m.y - lastM.y) > 0.5f;
    lastM = m;
    int hov = -1;
    for (int id = 0; id < skills::NSKILL; ++id) if (CheckCollisionPointRec(m, SkillRect(id))) hov = id;
    if (moved && hov >= 0) treeSel = hov;
    if (treeSel < 0) treeSel = 0;
    const int b = treeSel / 8, t = (treeSel % 8) / 2, c = treeSel % 2;
    auto Go = [&](int nb, int nt, int nc) { treeSel = std::clamp(nb, 0, 2) * 8 + std::clamp(nt, 0, 3) * 2 + std::clamp(nc, 0, 1); };
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) Go(b, t + 1, c);
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) Go(b, t - 1, c);
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) { if (c == 0) Go(b, t, 1); else if (b < 2) Go(b + 1, t, 0); }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) { if (c == 1) Go(b, t, 0); else if (b > 0) Go(b - 1, t, 1); }
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hov >= 0;
    if (click) treeSel = hov;
    if (click || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_E)) {
        if (RankSkill(treeSel)) { SfxUi("learn", 0.6f, 1.1f); panelFlash[0] = 0.35f; }
        else SfxUi("ui_error", 0.6f);
    }
    panelFlash[0] = std::max(0.0f, panelFlash[0] - GetFrameTime());
}

void Game::DrawSkillTab() {
    const float pulse = 0.5f + 0.5f * std::sin(time * 5);
    const int sr = 0;                                        // Arcane tiers open from tree points only (spell ranks no longer count)
    for (int b = 0; b < skills::NBRANCH; ++b) {
        const float x = (float)(CP_X + 14 + b * 186);
        const Color bc = BRANCH_COL[b];
        const int spent = skills::Spent(pl.tree, b, sr);
        ui::Text(skills::BRANCH_NAME[b], (int)x, CP_Y + 44, 10, bc);
        const char* sp = TextFormat("%d pts", spent);
        ui::Text(sp, (int)(x + 172 - ui::Measure(sp, 10)), CP_Y + 44, 10, MUTE);
        DrawLineEx({ x, (float)CP_Y + 57 }, { x + 172, (float)CP_Y + 57 }, 1, { bc.r, bc.g, bc.b, 120 });
        for (int t = 0; t < 4; ++t) {
            const bool open = spent >= skills::TIER_REQ[t];
            if (!open) ui::Text(TextFormat("needs %d", skills::TIER_REQ[t]), (int)x + 64, CP_Y + 62 + t * 52, 10, { 110, 104, 112, 255 });
            else if (t > 0) DrawLineEx({ x + 86, (float)CP_Y + 60 + t * 52 }, { x + 86, (float)CP_Y + 70 + t * 52 }, 1, { bc.r, bc.g, bc.b, 90 });
        }
        for (int k = 0; k < 8; ++k) {
            const int id = b * 8 + k;
            const Rectangle r = SkillRect(id);
            const skills::Node& n = skills::NODES[id];
            const int rk = pl.tree[id];
            const bool open = skills::TierOpen(pl.tree, id, sr), maxed = rk >= n.maxRank, sel = treeSel == id;
            const bool can = open && !maxed && pl.skillPoints > 0;
            DrawRectangleRec(r, open ? Color{ 32, 30, 40, 255 } : Color{ 22, 20, 26, 255 });
            if (rk > 0) DrawRectangleGradientV((int)r.x, (int)r.y, (int)r.width, (int)r.height, { bc.r, bc.g, bc.b, 60 }, { bc.r, bc.g, bc.b, 8 });
            DrawRectangleLinesEx(r, sel ? 1.5f : 1.0f, sel ? bc : rk > 0 ? Color{ (unsigned char)(bc.r * 0.7f), (unsigned char)(bc.g * 0.7f), (unsigned char)(bc.b * 0.7f), 255 } : Color{ 62, 60, 70, 255 });
            if (sel && panelFlash[0] > 0) DrawRectangleRec(r, { 255, 255, 255, (unsigned char)(160 * panelFlash[0] / 0.35f) });
            ui::Text(n.name, (int)r.x + 5, (int)r.y + 5, 10, open ? (rk > 0 ? TEXT : Color{ 190, 186, 190, 255 }) : Color{ 96, 92, 100, 255 });
            for (int p = 0; p < n.maxRank; ++p) DrawRectangle((int)r.x + 5 + p * 9, (int)r.y + 26, 7, 5, p < rk ? bc : Color{ 58, 56, 64, 255 });
            if (!open) {                                       // padlock
                const float lx = r.x + r.width - 11, ly = r.y + 28;
                DrawRing({ lx, ly - 3 }, 2.5f, 3.6f, 180, 360, 8, { 96, 92, 100, 255 });
                DrawRectangle((int)lx - 4, (int)ly - 2, 8, 6, { 96, 92, 100, 255 });
            } else if (can) {
                Vector2 pc = { r.x + r.width - 10, r.y + 28 };
                DrawCircleV(pc, 5 + pulse, { 60, 110, 170, 230 });
                DrawRectangle((int)pc.x - 3, (int)pc.y - 1, 6, 2, WHITE); DrawRectangle((int)pc.x - 1, (int)pc.y - 3, 2, 6, WHITE);
            } else if (maxed) ui::Text("MAX", (int)(r.x + r.width - ui::Measure("MAX", 10) - 5), (int)r.y + 24, 10, bc);
        }
    }
    // ---- description of the selected node
    if (treeSel >= 0 && treeSel < skills::NSKILL) {
        const skills::Node& n = skills::NODES[treeSel];
        const int y = CP_Y + 282, b = treeSel / 8;
        DrawRectangle(CP_X + 12, y - 4, CP_W - 24, 34, { 28, 26, 34, 255 });
        DrawRectangle(CP_X + 12, y - 4, 3, 34, BRANCH_COL[b]);
        ui::Text(TextFormat("%s  -  rank %d / %d", n.name, pl.tree[treeSel], n.maxRank), CP_X + 22, y, 10, BRANCH_COL[b]);
        ui::Text(n.desc, CP_X + 22, y + 14, 10, TEXT);
        const int need = skills::TIER_REQ[skills::TierOf(treeSel)];
        if (!skills::TierOpen(pl.tree, treeSel, 0)) {
            const char* t = TextFormat("Spend %d points in %s to open this tier", need, skills::BRANCH_NAME[b]);
            ui::Text(t, CP_X + CP_W - 16 - ui::Measure(t, 10), y, 10, { 220, 140, 120, 255 });
        }
    }
}
