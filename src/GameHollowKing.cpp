#include "GameInternal.h"

namespace { constexpr int Floor=20, Left=12, Right=72; constexpr float Ground=Floor*32.f; }

void Game::EnterThroneTerrace() {
    throne={}; throne.checkpoint=true; restDepth=9; depth=9;
    lvl={}; lvl.throneTerrace=true; lvl.depth=9; lvl.seed=runSeed^0x484B494Eu;
    lvl.w=78; lvl.h=34; lvl.tiles.assign(lvl.w*lvl.h,world::Empty); lvl.surf.assign(lvl.w,-1);
    for(int x=3;x<=Right;++x) {
        lvl.surf[x]=Floor;
        for(int y=Floor;y<Floor+4;++y) lvl.tiles[y*lvl.w+x]=world::Solid;
    }
    lvl.start={6*32.f,Ground}; lvl.exit={-1000,Ground};
    enemies.clear(); enemies.reserve(64); arrows.clear(); rocks.clear(); shocks.clear(); bolts.clear(); fx.clear();
    loot.clear(); orbs.clear(); scrolls.clear(); parts.clear(); texts.clear(); waveDone.clear();
    crumbleT.clear(); crumbleGone.clear(); cacheOpen.clear(); remainsOk=false;
    pl.box.x=lvl.start.x; pl.box.y=Ground-pl.box.h; pl.vel={}; pl.onGround=true;
    pl.peakY=pl.box.y; pl.lastSafe={pl.box.x,pl.box.y}; pl.facing=1; pl.invuln=1;
    pl.hanging=pl.hangUnder=false; pl.pullT=pl.rollT=pl.attackT=pl.burnT=pl.novaT=0; pl.drawing=false;
    pl.hp=pl.st.MaxHp(); pl.mana=pl.st.MaxMana(); pl.stamina=pl.st.MaxStamina();
    campfire={8*32.f,Ground}; cam={pl.box.x,Ground-85}; banner=0;
    flashT=0; thunderT=3; pursuitWidth=0;
    Enemy e; e.kind=HollowKing; e.uid=++uidNext; e.box={45*32.f,Ground-114,64,114};
    e.hp=e.maxHp=2400; e.dmg=27; e.speed=55; e.facing=-1; e.onGround=true; e.home=0;
    e.ai=Enemy::Patrol; e.bcd=1.5f; enemies.push_back(e);
    Notice("THRONE TERRACE - Rest at the fire. Beyond the gate, the King waits.",{218,208,181,255});
}

bool Game::DamageHollowKing(Enemy& e,float& dmg) {
    if(!throne.active || throne.ward || e.hp<=0 || throne.won) {
        if(throne.ward && e.hurtT<=0) { e.hurtT=.15f; }
        return true;
    }
    dmg=std::max(0.f,dmg); e.freezeT=e.rootT=e.stunT=0;
    if(throne.phase==1 && e.hp-dmg<=e.maxHp*.6f) {
        dmg=std::max(0.f,e.hp-e.maxHp*.6f); throne.phase=2; throne.ward=true;
        e.ai=Enemy::Windup; e.bstate=4; e.aiT=e.bt=1.4f; e.bcd=1.5f; e.vel={};
        throne.lightning=1.4f; throne.combo=0;
        Notice("STONE WARD - Defeat both Ruin Sentinels to break it!",{199,224,243,255});
        Sfx("rock_smash",Center(e.box),1,.45f); shake=.4f;
    } else if(throne.phase==2 && e.hp-dmg<e.maxHp*.3f) {
        throne.phase=3; throne.crumble=1.6f; throne.combo=0;
        e.ai=Enemy::Recover; e.bstate=0; e.aiT=e.bt=1.2f; e.bcd=0; e.vel={};
        Notice("THE CROWN BREAKS - The terrace edges are collapsing!",{255,160,74,255});
        Sfx("shatter",Center(e.box),1,.6f); flashT=.45f; shake=.65f;
    }
    if(e.hp-dmg<=0) {
        ++kills;
        e.hp=0; e.vel={}; e.ai=Enemy::Recover; e.bstate=5; throne.death=.001f;
        throne.ward=false; throne.marks.clear(); shocks.clear(); rocks.clear();
        for(auto& other:enemies) if(other.kind!=HollowKing) other.alive=false;
        Sfx("rock_smash",Center(e.box),1,.35f); Sfx("shatter",Center(e.box),1,.5f); shake=.7f;
        return true;
    }
    return false;
}

void Game::UpdateThrone(float dt) {
    if(!lvl.throneTerrace) return;
    for(auto& e:enemies)if(e.kind==HollowKing)kinganim::Update(e,dt,throne.death);
    if(throne.death>0) { float before=throne.death;throne.death+=dt; pl.invuln=1; throne.marks.clear(); shocks.clear();
        if(before<2.15f && throne.death>=2.15f) {shake=.55f;Sfx("rock_smash",Center(enemies.front().box),1,.4f);Event(EV_LAND,{Center(enemies.front().box).x,Ground},1200);}
        if(throne.death>3.2f && pl.hp>0) { throne.won=true; throne.active=false; state=State::Victory; combatMusic=false; SfxUi("levelup",1,.65f); }
        return;
    }
    if(!throne.active && pl.box.x>Left*32.f+18) {
        throne.active=true; throne.clock=0;
        // Shut the gate behind the hero; the checkpoint stays outside the combat lane.
        for(int y=0;y<Floor;++y) lvl.tiles[y*lvl.w+Left-1]=world::Solid;
        for(auto& e:enemies) if(e.kind==HollowKing) { e.home=1; e.ai=Enemy::Chase; }
        Notice("THE HOLLOW KING",{242,208,155,255}); Sfx("rock_smash",Center(pl.box),1,.35f); shake=.35f;
    }
    if(!throne.active) return;
    throne.clock+=dt;
    // Spawn outside UpdateEnemies so adding guardians cannot invalidate the current enemy reference.
    if(throne.ward && !throne.summoned) {
        throne.summoned=true;
        float kingX=45*32.f;
        for(const auto& e:enemies) if(e.kind==HollowKing) kingX=Center(e.box).x;
        for(float dx:{-180.f,180.f}) {
            const size_t n=enemies.size(); SpawnHeavy(std::clamp(kingX+dx,(Left+5)*32.f,(Right-5)*32.f),threat,5);
            if(enemies.size()>n) { auto& s=enemies.back(); s.home=-90; s.form=0; s.scale=.76f;
                s.box.w=38; s.box.h=72; s.box.y=Ground-72; s.hp=s.maxHp=240; s.dmg=19; s.speed=67; }
        }
    }
    if(throne.ward && throne.summoned) {
        bool guardians=false; for(const auto& e:enemies) if(e.alive && e.kind==5 && e.home==-90) guardians=true;
        if(!guardians) { throne.ward=false; Sfx("shatter",Center(pl.box),.9f,.8f);
            Notice("The stone ward shatters. The King is vulnerable!",{229,214,177,255});
            for(auto& e:enemies) if(e.kind==HollowKing) { e.ai=Enemy::Recover;e.bstate=4;e.aiT=e.bt=1.3f;e.bcd=1.5f; }
        }
    }
    if(throne.phase>=2) {
        throne.lightning-=dt;
        if(throne.lightning<=0) {
            const float x=Center(pl.box).x;
            for(float dx:{-110.f,0.f,110.f}) throne.marks.push_back({std::clamp(x+dx,(Left+2)*32.f,(Right-2)*32.f),1.25f,0,false});
            throne.lightning=throne.phase==3?5.2f:6.5f;
            for(auto& e:enemies) if(e.kind==HollowKing && e.ai!=Enemy::Lunge && e.ai!=Enemy::Strike && !(throne.ward && e.bstate==4)) { e.ai=Enemy::Windup;e.bstate=4;e.aiT=e.bt=1.25f; }
            Sfx("orb",{x,Ground},.8f,.6f);
        }
    }
    for(auto& m:throne.marks) {
        m.remaining-=dt;
        if(!m.struck && m.remaining<=0) {
            m.struck=true; m.flash=.24f; flashT=.25f; shake=std::max(shake,.18f);
            if(Overlap({m.x-24,Ground-550,48,570},pl.box) && pl.rollT<=0) DamagePlayer(30,Center(pl.box).x<m.x?-1.f:1.f);
            Burst({m.x,Ground},{170,208,255,255},16,180); Sfx("explode",{m.x,Ground},.9f,.55f);
        } else if(m.struck) m.flash-=dt;
    }
    std::erase_if(throne.marks,[](const auto& m){return m.struck && m.flash<=0;});
    if(throne.phase==3 && throne.edge<3) {
        throne.crumble-=dt;
        if(throne.crumble<=0) {
            for(int x:{Left+throne.edge,Right-throne.edge}) {
                lvl.surf[x]=-1;
                for(int y=Floor;y<Floor+4;++y) lvl.tiles[y*lvl.w+x]=world::Empty;
                Event(EV_BREAK,{x*32.f+16,Ground},0,{173,165,146,255});
            }
            ++throne.edge; throne.crumble=2.6f; shake=.35f; Sfx("rock_smash",{cam.x,Ground},.8f,.5f);
            const int safe=int(pl.lastSafe.x/32);
            if(safe>=0 && safe<lvl.w && lvl.surf[safe]<0) pl.lastSafe={(Left+4)*32.f,Ground-pl.box.h};
        }
    }
}

void Game::UpdateHollowKing(Enemy& e,float dt) {
    e.rootT=e.freezeT=e.stunT=0;
    if(!throne.active || e.hp<=0) { e.vel={}; return; }
    const float cx=Center(e.box).x, dx=Center(pl.box).x-cx, adx=std::fabs(dx);
    const bool rage=throne.phase==3; const float rate=rage?1.4f:1.f;
    if(throne.ward) { e.vel={}; return; } // Hold the raised sword while sustaining the ward.
    auto Wind=[&](int attack) {
        e.bstate=attack; e.ai=Enemy::Windup; e.vel.x=0;
        e.aiT=(attack==1? .95f:attack==2?1.2f: .95f)/rate; e.bt=e.aiT;
        Sfx(attack==2?"rock_smash":"swing",Center(e.box),.6f,.45f);
    };
    auto Hit=[&](float reach,float top,float height,float mult) {
        Box hit{e.facing>0?cx:cx-reach,Ground-top,reach,height};
        if(Overlap(hit,pl.box) && pl.rollT<=0) DamagePlayer(e.dmg*mult,float(e.facing));
    };
    if(e.ai==Enemy::Windup) {
        e.vel.x=0;
        if(e.aiT<=0) {
            e.dealtHit=false;
            if(e.bstate==3) {e.ai=Enemy::Lunge;e.aiT=e.bt=1.6f/rate;e.vel.x=e.facing*(rage?240.f:180.f);}
            else if(e.bstate==4) {e.ai=Enemy::Recover;e.aiT=e.bt=.75f/rate;}
            else {e.ai=Enemy::Strike;e.aiT=e.bt=(e.bstate==2?.44f:.38f)/rate;}
        }
    } else if(e.ai==Enemy::Strike) {
        e.vel.x=0;
        if(!e.dealtHit && e.aiT<=e.bt*.15f) {
            e.dealtHit=true;
            if(e.bstate==1) { Hit(155,65,62,1);Sfx("swing",Center(e.box),1,.4f); }
            if(e.bstate==2) {
                    Hit(105,130,140,1.35f);
                    Shock w;w.pos={cx+e.facing*65,Ground};w.speed=rage?350.f:280.f;w.dmg=22;w.life=3;
                    w.dir=-1;shocks.push_back(w);w.dir=1;shocks.push_back(w);
                    Sfx("explode_big",w.pos,1,.45f);Event(EV_LAND,w.pos,1500);shake=.4f;
            }
        }
        if(e.aiT<=0) {e.ai=Enemy::Recover;e.aiT=e.bt=(e.bstate==2?1.05f:.7f)/rate;}
    } else if(e.ai==Enemy::Lunge) {
        e.vel.x=e.facing*(rage?240.f:180.f);
        if(!e.dealtHit && Overlap({e.box.x-15,e.box.y+15,e.box.w+30,e.box.h-15},pl.box) && pl.rollT<=0) {DamagePlayer(e.dmg*1.1f,float(e.facing));e.dealtHit=true;}
        if(e.aiT<=0 || e.box.x< (Left+4)*32 || e.box.x>(Right-4)*32) {e.ai=Enemy::Recover;e.aiT=e.bt=.85f/rate;e.vel.x=0;}
    } else if(e.ai==Enemy::Recover) {
        e.vel.x=0;
        if(e.aiT<=0) {
            if(rage && e.bstate!=4 && throne.combo<2) {++throne.combo;Wind(e.bstate==1?2:1);}
            else {throne.combo=0;e.ai=Enemy::Chase;e.bcd=rage?.5f:.9f;}
        }
    } else {
        if(adx>25)e.facing=dx<0?-1:1;
        e.bcd-=dt;
        const bool turned=std::fabs(kinganim::AngleDelta(e.kingMotion.yaw,e.facing>0?-.48f:PI+.48f))<.12f;
        e.vel.x=turned && adx>95?e.facing*e.speed*rate:0;
        if(turned && e.bcd<=0) { const int attack=throne.attack++%3; Wind(attack==2 || adx>300?3:attack==0?1:2); }
    }
    e.vel.y=std::min(e.vel.y+GRAVITY*dt,MAX_FALL);
    world::MoveAndCollide(lvl,e.box,e.vel,dt,e.onGround,false);
    e.box.x=std::clamp(e.box.x,(Left+4)*32.f,(Right-4)*32.f-e.box.w);
}

void Game::DrawKingHud(Texture2D bar) {
    if(!lvl.throneTerrace || !throne.active) return;
    const Enemy* king=nullptr;for(const auto& e:enemies)if(e.kind==HollowKing)king=&e;
    if(!king)return;
    const float hp=std::clamp(king->hp/king->maxHp,0.f,1.f);
    const float x=200,y=275,w=240,h=80;
    if(bar.id) {
        // Preserve the painted artwork's proportions beneath the combat lane.
        Rectangle src{0,0,float(bar.width),float(bar.height)},dst{x,y,w,h};
        DrawTexturePro(bar,src,dst,{},0,WHITE);
        // Darken only depleted fill; preserve the generated crown, title and frame.
        const float x0=x+w*128/2172, x1=x+w*2040/2172;
        const float cut=x0+(x1-x0)*hp;
        if(hp<1) DrawTexturePro(bar,{128+1912*hp,416,1912*(1-hp),65},{cut,y+h*416/724,x1-cut,h*65/724},{},0,{35,40,55,255});
        for(float k:{.3f,.6f})DrawRectangle(int(x0+(x1-x0)*k),int(y+h*416/724),1,int(h*65/724)+1,{223,201,160,255});
    } else {
        DrawText("THE HOLLOW KING",250,306,10,{232,214,179,255});DrawRectangle(205,325,230,8,{35,41,52,255});
        DrawRectangle(205,325,int(230*hp),8,{239,126,42,255});for(float k:{.3f,.6f})DrawRectangle(int(205+230*k),325,1,8,{223,201,160,255});
    }
    const char* label=throne.ward?"STONE WARD - DEFEAT THE TWO SENTINELS":throne.phase==3?"ENRAGED":throne.phase==2?"WARD BROKEN":"THRONE TERRACE";
    DrawText(label,VW/2-MeasureText(label,8)/2,350,8,throne.ward?Color{193,219,247,255}:Color{237,195,139,255});
}

void Game::DebugKing(int phase) {
    EnterDepth(9); EnterThroneTerrace(); state=State::Playing; bot=false;
    pl.level=10;pl.st.str=pl.st.dex=pl.st.intl=pl.st.vit=pl.st.agi=12;
    RecalcBonus();pl.hp=pl.st.MaxHp();pl.mana=pl.st.MaxMana();pl.stamina=pl.st.MaxStamina();
    pl.box.x=39*32.f;pl.box.y=Ground-pl.box.h;pl.invuln=0;cam={pl.box.x+100,Ground-88};
    UpdateThrone(0);
    auto& e=enemies.front();
    if(phase>=2) {float d=e.maxHp;DamageEnemy(e,d,false,0);UpdateThrone(0);}
    if(phase>=3) {
        for(auto& s:enemies)if(s.kind==5)s.alive=false;
        UpdateThrone(0);for(auto& k:enemies)if(k.kind==HollowKing)DamageEnemy(k,k.maxHp*.31f,false,0);
        UpdateThrone(0);
    }
    if(phase==4)for(auto& k:enemies)if(k.kind==HollowKing)DamageEnemy(k,k.maxHp,false,0);
    if(phase==5) {pl.hp=0;state=State::Dead;wakeDepth=9;}
}

bool Game::TestHollowKing() {
    runSeed=42;EnterDepth(9);EnterThroneTerrace();state=State::Playing;
    bool ok=lvl.throneTerrace && lvl.w>=70 && campfire.x<Left*32 && enemies.size()==1;
    pl.box.x=Left*32.f+30;UpdateThrone(0);ok &= throne.active;
    DamageEnemy(enemies[0],99999,false,0);ok &= throne.phase==2 && throne.ward && std::fabs(enemies[0].hp-1440)<.01f;
    UpdateThrone(0);int count=0;for(const auto& e:enemies)if(e.kind==5 && e.alive)++count;ok &=count==2;
    float hp=enemies[0].hp;DamageEnemy(enemies[0],99999,false,0);ok &=enemies[0].hp==hp;
    enemies[1].alive=false;UpdateThrone(0);ok &=throne.ward;
    enemies[2].alive=false;UpdateThrone(0);ok &=!throne.ward;
    // Trigger each attack and assert its distinct gameplay effect.
    auto& e=enemies[0];pl.invuln=0;pl.hp=1000;pl.box={e.box.x-100,Ground-38,18,38};
    e.facing=-1;e.ai=Enemy::Windup;e.bstate=1;e.aiT=0;UpdateHollowKing(e,.01f);ok &=pl.hp==1000 && e.ai==Enemy::Strike;
    e.aiT=e.bt*.15f;UpdateHollowKing(e,.01f);ok &=pl.hp<1000;
    float hitHp=pl.hp;pl.invuln=0;UpdateHollowKing(e,.01f);ok &=pl.hp==hitHp;
    shocks.clear();e.ai=Enemy::Windup;e.bstate=2;e.aiT=0;UpdateHollowKing(e,.01f);ok &=shocks.empty();
    e.aiT=0;UpdateHollowKing(e,.01f);ok &=shocks.size()==2;
    e.ai=Enemy::Windup;e.bstate=3;e.aiT=0;UpdateHollowKing(e,.01f);ok &=e.ai==Enemy::Lunge && e.vel.x<0;
    throne.lightning=0;UpdateThrone(.01f);ok &=throne.marks.size()==3;
    pl.invuln=0;pl.rollT=0;float before=pl.hp;UpdateThrone(1.3f);ok &=pl.hp<before;
    DamageEnemy(e,750,false,0);ok &=throne.phase==3;
    UpdateThrone(2);ok &=throne.edge==1 && lvl.surf[Left]<0 && lvl.At(Left,Floor)==world::Empty;
    e.ai=Enemy::Recover;e.aiT=0;e.bstate=1;UpdateHollowKing(e,.01f);ok &=throne.combo==1 && e.ai==Enemy::Windup;
    pl.hp=100;DamageEnemy(e,99999,false,0);UpdateThrone(3.3f);ok &=state==State::Victory && throne.won;
    // A fresh attempt reconstructs the campfire, floor, ward, guardians and full-health king.
    wakeDepth=9;StartRun();ok &=lvl.throneTerrace && !throne.active && throne.phase==1 && throne.edge==0 && enemies.size()==1 && enemies[0].hp==enemies[0].maxHp;
    // Optional save metadata keeps old saves compatible and restores this specific checkpoint.
    ok &= SaveSlot(10); throne={}; EnterDepth(1); ok &=LoadSlot(10);
    ok &=lvl.throneTerrace && throne.checkpoint && !throne.active && restDepth==9;
    std::remove((std::string(GetApplicationDirectory())+"saves/slot11.sav").c_str());
    NewGame();ok &=!throne.checkpoint && !lvl.throneTerrace && depth==1;
    return ok;
}
