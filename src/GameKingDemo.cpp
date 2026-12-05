#include "GameInternal.h"
#include <cstdio>

void Game::BeginKingDemo() {
    // A separate exhibition character: never load or save over the player's run.
    pl=Player{}; botT=0; hitStop=0;
    DebugKing(1);
    pl.level=25; pl.st.str=20; pl.st.dex=10; pl.st.intl=18; pl.st.vit=23; pl.st.agi=26;
    pl.xp=rpg::XpToNext(pl.level)-600;
    pl.tree[skills::BL_EDGE]=3;pl.tree[skills::BL_SKIN]=3;pl.tree[skills::BL_SWEEP]=2;
    pl.tree[skills::BL_RIPOSTE]=1;pl.tree[skills::BL_BULWARK]=2;
    pl.tree[skills::HU_AIM]=3;pl.tree[skills::HU_FLEET]=1;pl.tree[skills::HU_DRAW]=2;pl.tree[skills::HU_EVADE]=2;
    pl.tree[skills::AR_ATTUNE]=1; // 20 tree points + four spell upgrades = 24 earned points.
    pl.weaponRank=3; DebugWeapons(); DebugRanks(2); RecalcBonus();
    pl.hp=pl.st.MaxHp(); pl.mana=pl.st.MaxMana(); pl.stamina=pl.st.MaxStamina();
    bot=true;
    Notice("BOSS DEMO - level 25 veteran / nearing level 26",{201,219,242,255});
}

Game::Input Game::KingBotInput(float dt) {
    Input in{}; botT+=dt;
    const float x=Center(pl.box).x;
    const Enemy* target=nullptr;
    float best=1e9f;
    for(const auto& e:enemies) {
        if(!e.alive || e.hp<=0 || (throne.ward && e.kind==HollowKing)) continue;
        float d=std::fabs(Center(e.box).x-x);
        if(d<best) {best=d;target=&e;}
    }
    if(!target || throne.death>0) return in;
    float dx=Center(target->box).x-x;
    const int toward=dx<0?-1:1;
    const float rollCost=10.f*std::max(0.f,1-.3f*Rank(skills::HU_EVADE));
    auto CanRoll=[&](){return pl.rollT<=0 && pl.rollCd<=0 && pl.exhaustT<=0 && pl.stamina>=rollCost+2;};
    auto Move=[&](int dir) {in.left=dir<0;in.right=dir>0;};
    if(best>target->box.w*.5f+22 || pl.facing!=toward) Move(toward);

    // Stay on the intact floor even when the king charges to an edge.
    if(x<18*32.f) Move(1);
    if(x>66*32.f) Move(-1);
    for(const auto& mark:throne.marks) {
        if(!mark.struck && mark.remaining<.75f && std::fabs(mark.x-x)<42) {
            // Leave the entire cluster instead of stepping into its adjacent mark.
            float center=throne.marks.size()>1?throne.marks[1].x:mark.x;
            Move(center<42*32.f?1:-1); in.roll=mark.remaining<.22f && CanRoll();
            return in;
        }
    }
    for(const auto& e:enemies) {
        if(!e.alive || e.hp<=0) continue;
        float d=std::fabs(Center(e.box).x-x);
        if(e.kind==HollowKing && e.ai==Enemy::Strike && !e.dealtHit && e.aiT<e.bt*.50f && d<190 && (x-Center(e.box).x)*e.facing>0) {
            if(e.bstate==2) {in.jumpP=pl.onGround;in.jumpH=true;}
            else {Move(Center(e.box).x<x?-1:1);in.roll=CanRoll();}
        }
        if(e.ai==Enemy::Lunge && d<100 && (x-Center(e.box).x)*e.facing>0) {Move(Center(e.box).x<x?-1:1);in.roll=CanRoll();}
    }
    for(const auto& s:shocks) if(std::fabs(s.pos.x-x)<115 && pl.onGround) in.jumpP=in.jumpH=true;
    if(!pl.onGround && pl.vel.y<0) in.jumpH=true;
    if(in.roll) return in;
    const bool reserve=pl.stamina<rollCost+10 || pl.exhaustT>0;
    if(best<target->box.w*.5f+40 && !reserve) in.attack=std::fmod(botT,.6f)<dt;
    if(reserve && best<120 && pl.rollT<=0)Move(-toward);
    if(best>85 && best<430 && std::fmod(botT,2.f)<dt && pl.mana>=ManaCost(SP_FIRE) && pl.spellCd[SP_FIRE]<=0)
        in.spell=SP_FIRE;
    if(throne.ward && best<230 && pl.mana>=ManaCost(SP_LIGHTNING) && pl.spellCd[SP_LIGHTNING]<=0)
        in.spell=SP_LIGHTNING;
    return in;
}

bool Game::TestKingDemo() {
    FILE* f=std::fopen("king_demo_test.txt","w");
    bool ok=true;
    runSeed=42;BeginKingDemo();pl.hp=150;Input still{};forcedInput=&still;UpdatePlayer(.1f);forcedInput=nullptr;
    ok &=pl.hp==150; // No passive healing while the boss is active.
    GainXp(600);ok &=pl.level==26 && pl.hp==150; // Growth increases capacity, never refills it.
    if(f)std::fprintf(f,"Combat regen and level-up health preservation: %s\n",ok?"PASS":"FAIL");
    for(unsigned seed:{42u,7919u,23757u,128u,4096u,65537u}) for(float step:{1.f/60,1.f/30,1.f/144}) {
        runSeed=seed; rng=rpg::Rng(seed); BeginKingDemo();
        int attributes=pl.st.str+pl.st.dex+pl.st.intl+pl.st.vit+pl.st.agi;
        int spent=4;for(auto rank:pl.tree)spent+=rank;
        ok &=attributes==25+3*(pl.level-1) && spent==pl.level-1;
        bool ward=false,broken=false,rage=false; float elapsed=0,low=pl.hp,exhausted=0;
        for(int frame=0;frame<int(180/step) && state==State::Playing;++frame) {
            Update(step); elapsed+=step;
            low=std::min(low,pl.hp);if(pl.exhaustT>0)exhausted+=step;
            ward|=throne.ward;broken|=throne.summoned&&!throne.ward;rage|=throne.phase==3;
        }
        bool won=state==State::Victory && ward && broken && rage && pl.hp>0 && pl.level==26;
        ok &=won && exhausted==0;
        if(f) std::fprintf(f,"seed %u at %.0fHz: %s after %.1fs, HP %.0f/%.0f (minimum %.0f), level %d, exhausted %.2fs; ward %d, broken %d, rage %d\n",seed,1/step,won?"VICTORY":"FAIL",elapsed,pl.hp,pl.st.MaxHp(),low,pl.level,exhausted,ward,broken,rage);
    }
    if(f) std::fclose(f);
    return ok;
}
