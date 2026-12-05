#pragma once
#ifdef REBORN_GUNPLAY_QA
#include <intrin.h>
#include "pve_route_qa.h"
#include "pve_walk_qa.h"
#include "pve_combat_progress_qa.h"
#include "cooperative_natural_input.h"
#include "cooperative_navigation.h"
#include "gunplay_encounter_qa.h"
#include "gun_coverage_qa.h"
static DWORD gunplayStart,gunplayPolls,gunplayShots,gunplayBullets;
#include "combat_feedback_qa.h"
static int gunplayStage=-1;
static void** gunplayMouseTable;
static void** gunplayKeyboardTable;
static BYTE* gunplayMouseDevice;
static BYTE* gunplayKeyboardDevice;
static void** gunplayMouseOriginalTable;
static void** gunplayKeyboardOriginalTable;
static BYTE* gunplayVisibleManager;
static BYTE* gunplayAuthorityManager;
static int gunplayActiveLogic=-1;
static DWORD gunplayAttemptSequence,gunplayActiveAttempt;
static DWORD gunplayCommandSequence,gunplayActiveCommand;
static void** gunplayLogicOriginalTable;
static void** gunplayLogicTable;
static BYTE* gunplayLogicObject;
static void (__thiscall* gunplayOriginalLogicTick)(void*,int,float);
static void __fastcall gunplayLogicTick(void* logic,void*,int now,float delta) {
    float before=*(float*)(gunplayAuthorityManager+396);DWORD entered=GetTickCount()-gunplayStart;
    gunplayOriginalLogicTick(logic,now,delta);
    fprintf(logfile,"GUNPLAY logictick ms=%lu now=%d delta=%.9f clockBefore=%.9f clockAfter=%.9f visibleClock=%.9f\n",entered,now,delta,before,*(float*)(gunplayAuthorityManager+396),*(float*)(gunplayVisibleManager+396));
}
static bool gunplayAlignLocalTicks;
static bool gunplayPveTarget;
static bool gunplayPveScope;
static bool gunplayFirstPerson;
static int gunplayFixtureSlot;
static bool gunplayScopeTrack;
static float gunplayScopeAimTolerance=1.0f;
static float gunplayScopeAimOriginHeight=1.2f;
static bool gunplayNativeTargetCenter;
static bool gunplayNativeMuzzleOrigin,gunplayMuzzleObserved;
static float gunplayMuzzleLocalOffset[3];
static bool gunplaySingleApproach;
static bool gunplayJitter;
static bool gunplayNaturalPve;
static bool gunplayNaturalResupplyWeapon;
static DWORD gunplayNaturalLimit=1200000,gunplayEndedAt;
static DWORD gunplayTargetLimit=28000;
static int gunplayNaturalSlot=-1;
static DWORD gunplayNaturalSelectAt;
static bool gunplaySeekingAmmo;
static float gunplayAmmoPosition[3];
static bool gunplaySeekingHealth,gunplayHealthResupplyActive;
static float gunplayHealthPosition[3];
static BYTE* gunplayHealthObject;
// These values are read only by the QA natural-run diagnostics. The
// object pointer is a per-process identity, not a retail item identifier.
static BYTE* gunplayAmmoObject;
static DWORD gunplayResupplyDiagnosticRows;
static constexpr DWORD gunplayResupplyDiagnosticRowLimit=8192;
static bool gunplayResupplyDiagnosticLimitLogged;
static bool gunplaySeekingPortal;
static float gunplayPortalPosition[3];
static int gunplayPortalIndex=-1;
static int gunplayRoutePalace=-1,gunplayRouteStep;
static bool gunplayRouteReturning;
static bool gunplayCameraCycle;
static DWORD gunplayCameraCycleAt;
static bool gunplayCameraCycleObserved,gunplayCameraCycleDone;
static bool gunplayCancerLowerRoundtrip,gunplayDisableCancerWalk;
static bool gunplayCancerDescentStarted,gunplayCancerLowerReached;
static reborn::pveqa::CancerWalk gunplayCancerWalk;
static reborn::pveqa::CancerAscent gunplayCancerAscent;
static reborn::pveqa::NativePickupAscent gunplayHealthPickupAscent;
static BYTE* gunplayHealthPickupAscentObject;
static BYTE* gunplayHealthPickupAscentFinishedObject;
static int gunplayHealthPickupAscentLogPhase=-1;
static reborn::pveqa::CancerAscentPositionCache gunplayCancerAscentPosition;
static int gunplayCancerAscentLogPhase=-1;
static bool gunplayCancerAscentRouteReady,gunplayCancerAscentResetPending;
static int gunplayCancerAscentSampleState=-1;
static DWORD gunplayCancerJumpAt,gunplayCancerJumpSampleAt,gunplayCancerLandingAt;
static DWORD gunplayCancerRampStallAt;
static float gunplayTargetDistance;
static bool gunplayTargetTowerThreat;
static float gunplayApproachDistance=5.0f;
static bool gunplaySupportedEncounter,gunplayEncounterPlaced;
static std::vector<reborn::cooperativeqa::CollisionTriangle> gunplayEncounterTriangles;
static bool gunplayLoadEncounterGeometry() {
    using namespace reborn::cooperativeqa;
    wchar_t path[32768]={};DWORD length=GetEnvironmentVariableW(L"REBORN_GUNPLAY_STATIC_GEOMETRY",path,_countof(path));
    FILE* stream=nullptr;bool valid=false;char magic[4]={},hash[65]={};DWORD count=0;
    if(localProfile.scene==0 && length && length<_countof(path) && !_wfopen_s(&stream,path,L"rb") && stream){
        valid=fread(magic,1,4,stream)==4 && memcmp(magic,"CQM1",4)==0 &&
            fread(&count,4,1,stream)==1 && count==7728 && fread(hash,1,64,stream)==64 &&
            strcmp(hash,"89E4184FEFB345BAC2E88112377E52E6D87357E1512B40312B7BE72AAA08BA7F")==0;
        if(valid){gunplayEncounterTriangles.resize(count);
            valid=fread(gunplayEncounterTriangles.data(),sizeof(CollisionTriangle),count,stream)==count && fgetc(stream)==EOF;
            for(const auto& triangle:gunplayEncounterTriangles)
                if(!finite(triangle.a)||!finite(triangle.b)||!finite(triangle.c)){valid=false;break;}
        }
        fclose(stream);
    }
    if(!valid)gunplayEncounterTriangles.clear();
    fprintf(logfile,"GUNPLAY encountergeometry valid=%d triangles=%u sourceHash=%s collisionWrites=0\n",
        valid,(unsigned)gunplayEncounterTriangles.size(),hash);fflush(logfile);return valid;
}
static DWORD gunplayPveTargetId=0xffffffffu;
static BYTE* gunplayPveTargetWrapper;
static reborn::pveqa::CombatProgress gunplayCombatProgress;
static reborn::pveqa::CombatProgressInput gunplayCombatProgressInput;
static reborn::cooperativeqa::NavigationGraph gunplayNaturalNavigation;
static reborn::cooperativeqa::NavigationState gunplayNaturalRoute;
static void gunplayPosition(BYTE* node,float* out) {float scratch[3]={};float* value=((float* (__thiscall*)(void*,void*))(*(void***)node)[116/4])(node,scratch);memcpy(out,value,12);}
static bool gunplayTargetAimPoint(BYTE* unit,float* point) {
    BYTE* node=unit?*(BYTE**)(unit+4):nullptr;if(!node)return false;
    gunplayPosition(node,point);point[1]+=1.0f;
    if(!gunplayNativeTargetCenter)return true;
    // The original CPlayerNode ray broadphase uses its local center at +184,
    // transformed by the absolute matrix at +24. No native state is changed.
    if((BYTE*)(*(void***)node)[32/4]!=battleCore+0x71d80)return false;
    const float* center=(const float*)(node+184);const float* m=(const float*)(node+24);
    for(int i=0;i<3;++i){point[i]=m[i]*center[0]+m[4+i]*center[1]+m[8+i]*center[2]+m[12+i];
        if(!std::isfinite(point[i]))return false;}
    return true;
}
static bool gunplayPlayerAlive(BYTE* player) {
    BYTE* unit=player?*(BYTE**)(player+172):nullptr;
    return unit && ~**(int**)(unit+132)>0;
}
static void gunplayNaturalInventory(BYTE* unit,reborn::cooperativeqa::Weapon* weapons) {
    if(!weapons)return;
    for(int slot=0;slot<4;++slot){
        BYTE* weapon=unit?*(BYTE**)(unit+144+slot*4):nullptr;
        if(!weapon)continue;
        weapons[slot]={~**(int**)(weapon+924),~**(int**)(weapon+936),(int)*(DWORD*)(weapon+888)};
    }
}
static int gunplayChooseNaturalSlot(BYTE* unit) {
    if(!unit)return -1;
    reborn::cooperativeqa::Weapon weapons[4]{};gunplayNaturalInventory(unit,weapons);
    if(gunplayNaturalResupplyWeapon && gunplaySeekingAmmo)
        return reborn::cooperativeqa::chooseResupplyWeapon(weapons,4);
    return reborn::cooperativeqa::chooseCombatWeapon(weapons,4,gunplayNaturalSlot);
}
static int gunplayUpdateNaturalSlot(BYTE* unit,DWORD elapsed) {
    int wanted=gunplayChooseNaturalSlot(unit);
    if(wanted!=gunplayNaturalSlot){
        gunplayNaturalSlot=wanted;gunplayNaturalSelectAt=elapsed;
        fprintf(logfile,"GUNPLAY naturalselect ms=%lu slot=%d\n",elapsed,wanted);
    }
    return wanted;
}
static bool gunplayNeedsAmmo(BYTE* unit) {
    if(!unit)return false;
    reborn::cooperativeqa::Weapon weapons[4]{};gunplayNaturalInventory(unit,weapons);
    return reborn::cooperativeqa::chooseWeapon(weapons,4)<0;
}
static int gunplayNaturalHealthMaximum(BYTE* player) {
    BYTE* role=player?*(BYTE**)(player+56):nullptr;
    DWORD* encoded=role?*(DWORD**)(role+36):nullptr;
    return encoded?reborn::cooperativeqa::nativeHealthMaximum(~*encoded,*(float*)(role+96)):0;
}
static void gunplayNaturalWalkingInput(BYTE* data,BYTE* player,BYTE* unit,DWORD elapsed) {
    using namespace reborn::cooperativeqa;
    if(!gunplayNaturalPve || gunplayNaturalNavigation.nodes.empty() ||
       !unit || !player || !gunplayPlayerAlive(player) || nativeMatchEnded)return;
    float origin[3]={},goal[3]={};gunplayPosition(*(BYTE**)(unit+4),origin);
    if(gunplaySeekingAmmo)memcpy(goal,gunplayAmmoPosition,sizeof(goal));
    else if(gunplaySeekingHealth)memcpy(goal,gunplayHealthPosition,sizeof(goal));
    else if(gunplaySeekingPortal)memcpy(goal,gunplayPortalPosition,sizeof(goal));
    else {
        BYTE* target=gunplayPveTargetWrapper?*(BYTE**)(gunplayPveTargetWrapper+20):nullptr;
        if(!target || gunplayTargetDistance<=5.f){gunplayNaturalRoute={};return;}
        gunplayPosition(*(BYTE**)(target+4),goal);
    }
    Point current={origin[0],origin[1],origin[2]},destination={goal[0],goal[1],goal[2]},waypoint{};
    bool routed=navigationWaypoint(gunplayNaturalNavigation,current,destination,elapsed,gunplayNaturalRoute,waypoint);
    if(routed){
        Input movement{};movement.valid=true;
        movement=moveTowardWaypoint(movement,current,*(float*)(player+296),waypoint);
        data[0x11]=movement.forward?0x80:0;data[0x1f]=movement.backward?0x80:0;
        data[0x1e]=movement.left?0x80:0;data[0x20]=movement.right?0x80:0;data[0x39]=0;
    }else if(!allowUnroutedCombatApproach(current,destination,false)){
        data[0x11]=data[0x1f]=data[0x1e]=data[0x20]=data[0x39]=0;
        static DWORD lastVerticalRouteBlockLog=0;
        if(elapsed-lastVerticalRouteBlockLog>=1000){lastVerticalRouteBlockLog=elapsed;
            fprintf(logfile,"GUNPLAY verticalroute-block ms=%lu target=%lu origin=%.3f,%.3f,%.3f goal=%.3f,%.3f,%.3f deltaY=%.3f graphAttempted=%d graphPath=%u inputOnly=1 positionWrites=0\n",
                elapsed,gunplayPveTargetId,current.x,current.y,current.z,destination.x,destination.y,destination.z,
                destination.y-current.y,gunplayNaturalRoute.attempted,(unsigned)gunplayNaturalRoute.path.size());fflush(logfile);}
    }
    static DWORD lastLog=0;
    if(elapsed-lastLog>=1000){lastLog=elapsed;
        fprintf(logfile,"GUNPLAY walknavigation ms=%lu routed=%d resupply=%d health=%d path=%u cursor=%u origin=%.3f,%.3f,%.3f goal=%.3f,%.3f,%.3f waypoint=%.3f,%.3f,%.3f inputOnly=1 positionWrites=0\n",
            elapsed,routed,gunplaySeekingAmmo,gunplaySeekingHealth,(unsigned)gunplayNaturalRoute.path.size(),(unsigned)gunplayNaturalRoute.cursor,
            origin[0],origin[1],origin[2],goal[0],goal[1],goal[2],waypoint.x,waypoint.y,waypoint.z);
    }
}
static void gunplayUpdateCombatProgress(DWORD elapsed) {
    reborn::pveqa::CombatProgressSample sample;
    if(gunplayNaturalPve && localProfile.scene==0 && elapsed>=5000 && !nativeMatchEnded &&
       !gunplaySeekingAmmo && !gunplaySeekingPortal && gunplayPveTargetWrapper && gunplayAuthorityManager){
        BYTE* manager=gunplayAuthorityManager;BYTE* player=*(BYTE**)(manager+28);
        BYTE* unit=player?*(BYTE**)(player+172):nullptr;
        BYTE* pve=*(BYTE**)(manager+24);BYTE** monsters=pve?*(BYTE***)(pve+72):nullptr;
        int count=pve?*(int*)(pve+80):0;DWORD id=*(DWORD*)(gunplayPveTargetWrapper+88);
        for(int i=0;unit && monsters && i<count && i<8192;++i){
            BYTE* wrapper=monsters[i];if(!wrapper || *(DWORD*)(wrapper+88)!=id)continue;
            BYTE* target=*(BYTE**)(wrapper+20);BYTE* node=*(BYTE**)(unit+4);
            BYTE* targetNode=target?*(BYTE**)(target+4):nullptr;
            if(node && targetNode && (~**(int**)(unit+132))>0){
                float origin[3]={},destination[3]={};gunplayPosition(node,origin);gunplayPosition(targetNode,destination);
                float dx=destination[0]-origin[0],dz=destination[2]-origin[2];
                sample={id,~**(int**)(target+136),sqrtf(dx*dx+dz*dz),true};
            }
            break;
        }
    }
    bool wasActive=gunplayCombatProgress.active;
    DWORD skipBefore=gunplayCombatProgress.skipTarget;
    gunplayCombatProgressInput=gunplayCombatProgress.update(sample,elapsed);
    if(wasActive!=gunplayCombatProgress.active || skipBefore!=gunplayCombatProgress.skipTarget)fprintf(logfile,"GUNPLAY combatprogress ms=%lu target=%lu authorityHp=%d distance=%.3f recovery=%d suppressFire=%d right=%d skip=%lu inputOnly=1\n",elapsed,(DWORD)sample.target,sample.health,sample.distance,gunplayCombatProgressInput.recovery,gunplayCombatProgressInput.suppressFire,gunplayCombatProgressInput.right,(DWORD)gunplayCombatProgress.skipTarget);
}
static const char* gunplayCancerAscentPhaseName(reborn::pveqa::CancerAscent::Phase phase) {
    using Phase=reborn::pveqa::CancerAscent::Phase;
    switch(phase){
    case Phase::Idle:return "idle";case Phase::JumpPulse:return "jump";case Phase::JumpObserve:return "jump-observe";
    case Phase::JetPulse:return "jet-start";case Phase::Ascend:return "ascend";case Phase::JetRelease:return "jet-release";
    case Phase::Landing:return "landing";case Phase::AbortJetFinishOn:return "abort-finish-on";
    case Phase::AbortJetFinishOff:return "abort-finish-off";case Phase::AbortJetGap:return "abort-gap";
    case Phase::AbortJetRelease:return "abort-release";
    case Phase::Complete:return "complete";case Phase::Failed:return "failed";
    }
    return "invalid";
}
static float gunplayAngleDifference(float wanted,float current) {float d=wanted-current;while(d>180)d-=360;while(d<-180)d+=360;return d;}
static void gunplayCancelCancerAscentRoute(DWORD elapsed) {gunplayCancerAscent.cancel(elapsed);gunplayCancerAscentRouteReady=false;}
static void gunplayResetCancerAscentRoute(DWORD elapsed) {gunplayCancerAscentResetPending=true;gunplayCancelCancerAscentRoute(elapsed);}
static bool gunplayCancerAscentInput(BYTE* data,BYTE* unit,DWORD elapsed) {
    if(!gunplayNaturalPve || !gunplayCancerAscent.needsInput())return false;
    using namespace reborn::pveqa;
    Point position{};
    BYTE* player=gunplayVisibleManager?*(BYTE**)(gunplayVisibleManager+28):nullptr;
    BYTE* playerUnit=player?*(BYTE**)(player+172):nullptr;
    BYTE* node=unit?*(BYTE**)(unit+4):nullptr;
    int hp=playerUnit?(~**(int**)(playerUnit+132)):-1;
    bool knownDead=playerUnit && hp<=0;
    int gates=(!player?1:0)|(!playerUnit?2:0)|(!unit?4:0)|(!node?8:0)|
              (!gunplayCancerAscentRouteReady?16:0)|(nativeMatchEnded?32:0)|
              (knownDead?64:0);
    bool currentPosition=false;
    if(node && !nativeMatchEnded && !knownDead) {
        float native[3]={};gunplayPosition(node,native);
        Point sampled={native[0],native[1],native[2]};
        Point launch=CancerAscent::launchWaypoint(),goal=CancerAscent::waypoint();
        bool plausible=CancerAscentPositionCache::finite(sampled) &&
            horizontalSquared(sampled,launch)<=900.0f &&
            sampled.y>=launch.y-8.0f && sampled.y<=goal.y+6.0f;
        if(plausible)currentPosition=gunplayCancerAscentPosition.remember(sampled,elapsed);
        else gates|=128;
    }
    bool cachedPosition=!currentPosition && !nativeMatchEnded && !knownDead &&
        gunplayCancerAscentPosition.read(elapsed,&position);
    if(currentPosition) {
        gunplayCancerAscentPosition.read(elapsed,&position);
    }else if(!cachedPosition) {
        if(nativeMatchEnded || knownDead || !gunplayCancerAscentPosition.valid ||
           gunplayCancerAscentPosition.age(elapsed)>CancerAscentPositionCache::holdMs)
            gunplayCancerAscent.cancel(elapsed);
    }
    int source=currentPosition?0:cachedPosition?1:2;
    int sampleState=(gates<<2)|source;
    if(sampleState!=gunplayCancerAscentSampleState) {
        gunplayCancerAscentSampleState=sampleState;
        fprintf(logfile,"GUNPLAY cancerascent-sample ms=%lu gates=%d source=%d cacheAge=%lu hp=%d graceMs=%u\n",
                elapsed,gates,source,gunplayCancerAscentPosition.age(elapsed),hp,
                CancerAscentPositionCache::holdMs);
    }
    auto request=gunplayCancerAscent.update(position,elapsed);
    bool owns=request.active || request.complete || request.failed;
    if(owns) {
        // Always run after generic movement generation. The memset performed
        // by the DirectInput hook gives terminal and abort samples real key-up
        // edges even when the target, portal, or live-match gate has vanished.
        data[0x11]=request.forward?0x80:0;
        data[0x1e]=0;data[0x20]=0;
        data[0x39]=request.jump?0x80:0;
        data[0x12]=request.jetpack?0x80:0;
    }
    int phase=(int)gunplayCancerAscent.phase;
    if(phase!=gunplayCancerAscentLogPhase) {
        gunplayCancerAscentLogPhase=phase;
        fprintf(logfile,"GUNPLAY cancerascent ms=%lu phase=%d phaseName=%s attempts=%u inputOnly=1 position=%.3f,%.3f,%.3f jump=%d jetpack=%d forward=%d target=%.3f,%.3f,%.3f complete=%d failed=%d\n",elapsed,phase,gunplayCancerAscentPhaseName(gunplayCancerAscent.phase),gunplayCancerAscent.jumpAttempts,position.x,position.y,position.z,request.jump,request.jetpack,request.forward,request.target.x,request.target.y,request.target.z,request.complete,request.failed);
    }
    return owns;
}
static bool gunplayPortalLayout(BYTE* manager,reborn::pveqa::Point* points) {
    if(localProfile.scene!=1 || *(int*)(manager+280)!=33)return false;
    static BYTE* cachedManager=nullptr;static reborn::pveqa::Point cached[33]={};
    if(cachedManager==manager){memcpy(points,cached,sizeof(cached));return true;}
    BYTE** portals=*(BYTE***)(manager+272);if(!portals)return false;
    for(int i=0;i<33;++i){if(!portals[i])return false;float p[3]={};gunplayPosition(portals[i],p);points[i]={p[0],p[1],p[2]};}
    memcpy(cached,points,sizeof(cached));cachedManager=manager;
    return true;
}
static int gunplayPalace(BYTE* manager,const float* position) {
    if(localProfile.scene!=1)return -1;
    reborn::pveqa::Point points[33]={};if(!gunplayPortalLayout(manager,points))return -2;
    return reborn::pveqa::region({position[0],position[1],position[2]},points,33);
}
static bool gunplaySelectTowerThreat(BYTE* manager,const float* origin,DWORD& selectedId) {
    using namespace reborn::cooperativeqa;
    if(!manager || !origin || localProfile.scene!=1)return false;
    BYTE* pve=*(BYTE**)(manager+24);if(!pve)return false;
    BYTE** wrappers=*(BYTE***)(pve+72),**towerWrappers=*(BYTE***)(pve+92);
    int npcCount=*(int*)(pve+80),towerCount=*(int*)(pve+100);
    if(!wrappers || !towerWrappers || npcCount<=0 || npcCount>8192 || towerCount<=0 || towerCount>256)return false;
    static std::vector<Target> candidates;
    static std::vector<TowerThreat> towers;
    candidates.clear();towers.clear();
    if(candidates.capacity()<(size_t)npcCount)candidates.reserve((size_t)npcCount);
    if(towers.capacity()<(size_t)towerCount)towers.reserve((size_t)towerCount);
    for(int i=0;i<npcCount;++i){
        BYTE* wrapper=wrappers[i];BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;
        if(!unit)continue;int health=~**(int**)(unit+136);if(health<=0)continue;
        BYTE* node=*(BYTE**)(unit+4);if(!node)continue;float position[3]={};gunplayPosition(node,position);
        Target target{};target.id=*(DWORD*)(wrapper+88);target.position={position[0],position[1],position[2]};target.health=health;
        candidates.push_back(target);
    }
    for(int i=0;i<towerCount;++i){
        BYTE* wrapper=towerWrappers[i];BYTE* tower=wrapper?*(BYTE**)(wrapper+20):nullptr;
        if(!tower)continue;int health=*(int*)(tower+520);float position[3]={};gunplayPosition(tower,position);
        TowerThreat objective{};objective.position={position[0],position[1],position[2]};objective.health=health;
        towers.push_back(objective);
    }
    Point player={origin[0],origin[1],origin[2]};
    const Target* threat=nearestTowerThreat(player,candidates.data(),candidates.size(),towers.data(),towers.size(),12.0f,36.0f);
    if(!threat)return false;
    selectedId=threat->id;return true;
}
static void gunplayFindAmmo(BYTE* manager,DWORD elapsed) {
    static DWORD lastScan=0;if(elapsed-lastScan<1000)return;lastScan=elapsed;
    gunplaySeekingAmmo=false;
    gunplayAmmoObject=nullptr;memset(gunplayAmmoPosition,0,sizeof(gunplayAmmoPosition));
    gunplaySeekingHealth=false;
    gunplayHealthObject=nullptr;memset(gunplayHealthPosition,0,sizeof(gunplayHealthPosition));
    BYTE* player=*(BYTE**)(manager+28);BYTE* unit=player?*(BYTE**)(player+172):nullptr;
    if(!unit || !gunplayPlayerAlive(player))return;
    // Resupply is needed only after every native slot is exhausted. If any
    // slot still has reserve ammo, the input path will select/reload it.
    bool needed=gunplayNeedsAmmo(unit);
    int hp=~**(int**)(unit+132),hpMaximum=gunplayNaturalHealthMaximum(player);
    // Both natural PvE scenes use the native kind-0 health pickup. Keep this
    // as input-only navigation; the retail pickup remains the sole HP writer.
    bool healthNeeded=reborn::cooperativeqa::needsHealthResupply(
        hp,hpMaximum,gunplayHealthResupplyActive);
    gunplayHealthResupplyActive=healthNeeded;
    if(!healthNeeded&&!gunplayHealthPickupAscent.active())gunplayHealthPickupAscentFinishedObject=nullptr;
    BYTE* scene=*(BYTE**)(manager+8);if(!scene)return;
    BYTE* root=((BYTE* (__thiscall*)(void*))(*(void***)scene)[156/4])(scene);
    std::vector<BYTE*> nodes;if(root)nodes.push_back(root);
    float origin[3]={};gunplayPosition(*(BYTE**)(unit+4),origin);float nearest=1e30f,nearestHealth=1e30f;
    int palace=gunplayPalace(manager,origin);
    unsigned items=0,healthItems=0,eligibleHealth=0;
    unsigned supported=0,inactive=0,cooling=0,tooHigh=0,wrongPalace=0,eligible=0;
    // Read the native scene graph in the game thread; retain coordinates only.
    for(size_t i=0;i<nodes.size() && i<8192;++i){BYTE* node=nodes[i];
        int type=((int (__thiscall*)(void*))(*(void***)node)[140/4])(node);
        if(type==0x1000e){int kind=*(int*)(node+208);float position[3]={};gunplayPosition(node,position);++items;
            float cooldown=*(float*)(node+220);bool available=node[173]!=0,coolingDown=cooldown>0;
            bool active=available && !coolingDown;
            fprintf(logfile,"GUNPLAY pickup ms=%lu type=%d active=%d position=%.3f,%.3f,%.3f cooldown=%.3f\n",elapsed,kind,active,position[0],position[1],position[2],cooldown);
            bool ammoKind=reborn::cooperativeqa::ammoPickupKind(kind);
            bool healthKind=reborn::cooperativeqa::healthPickupKind(kind);
            if(ammoKind){
                ++supported;
                if(!available)++inactive;
                if(coolingDown)++cooling;
            }
            if(healthKind)++healthItems;
            float dx=position[0]-origin[0],dz=position[2]-origin[2];
            float distance=sqrtf(dx*dx+dz*dz),height=position[1]-origin[1];
            int itemPalace=((needed&&ammoKind)||(healthNeeded&&healthKind))&&active&&fabsf(height)<3.0f
                ? gunplayPalace(manager,position) : -3;
            bool sameFloorHealth=healthNeeded&&healthKind&&active&&fabsf(height)<3.0f&&itemPalace==palace;
            bool nearbyUpperHealth=healthNeeded&&healthKind&&active&&height>=3.0f&&height<=8.0f&&distance<=6.0f;
            bool healthCandidate=sameFloorHealth||nearbyUpperHealth;
            if(healthCandidate){
                ++eligibleHealth;float distanceSquared=dx*dx+height*height+dz*dz;
                if(distanceSquared<nearestHealth){nearestHealth=distanceSquared;
                    memcpy(gunplayHealthPosition,position,12);gunplaySeekingHealth=true;gunplayHealthObject=node;}
                fprintf(logfile,"GUNPLAY health-candidate ms=%lu object=%p active=%d cooldown=%.3f distanceXZ=%.3f heightDelta=%.3f hp=%d maximum=%d originRegion=%d itemRegion=%d route=%s eligible=1 inputOnly=1 positionWrites=0\n",
                    elapsed,(void*)node,active,cooldown,distance,height,hp,hpMaximum,palace,itemPalace,
                    nearbyUpperHealth?"bounded-native-ascent":"same-floor-navigation");
            }
            const char* reason=!needed?"ammo_not_needed":!ammoKind?"unsupported_kind":
                !available?"inactive":coolingDown?"cooldown":fabsf(height)>=3.0f?"height":
                itemPalace!=palace?"different_region":"eligible";
            if(needed && ammoKind && fabsf(height)>=3.0f)++tooHigh;
            else if(needed && ammoKind && active && itemPalace!=palace)++wrongPalace;
            bool candidate=needed && ammoKind && active && fabsf(height)<3.0f && itemPalace==palace;
            if(candidate){++eligible;float distanceSquared=dx*dx+dz*dz;
                if(distanceSquared<nearest){nearest=distanceSquared;memcpy(gunplayAmmoPosition,position,12);gunplaySeekingAmmo=true;gunplayAmmoObject=node;}
            }
            // Cap verbose per-object logs to keep very long QA runs bounded.
            // Existing pickup/resupply lines remain available after the cap.
            if(needed && gunplayResupplyDiagnosticRows<gunplayResupplyDiagnosticRowLimit){
                ++gunplayResupplyDiagnosticRows;
                fprintf(logfile,"GUNPLAY resupply-candidate ms=%lu object=%p type=%d available=%d cooldown=%.3f active=%d distanceXZ=%.3f heightDelta=%.3f originPalace=%d itemPalace=%d eligible=%d reason=%s\n",
                    elapsed,(void*)node,kind,available,cooldown,active,distance,height,palace,itemPalace,candidate,reason);
            }
        }
        BYTE* sentinel=node+128;BYTE* link=*(BYTE**)sentinel;
        for(unsigned count=0;link && link!=sentinel && count<8192 && nodes.size()<8192;++count){
            BYTE* child=*(BYTE**)(link+8);if(child)nodes.push_back(child);link=*(BYTE**)link;
        }
    }
    // Pin the observed target until its bounded native ascent has landed. The
    // controller stores coordinates only and never retains a dereferenced item.
    if(gunplayHealthPickupAscent.active()){
        gunplaySeekingHealth=true;memcpy(gunplayHealthPosition,&gunplayHealthPickupAscent.goal,sizeof(gunplayHealthPosition));
        gunplayHealthObject=gunplayHealthPickupAscentObject;
    }
    // When health is low, prefer the native health pickup over ammunition.
    // Both routes retain the original object and rely on normal collision.
    if(gunplaySeekingHealth){gunplaySeekingAmmo=false;gunplayAmmoObject=nullptr;}
    fprintf(logfile,"GUNPLAY resupply ms=%lu needed=%d seeking=%d items=%u nodes=%u truncated=%d supported=%u inactive=%u cooling=%u tooHigh=%u wrongPalace=%u eligible=%u targetObject=%p target=%.3f,%.3f,%.3f\n",
        elapsed,needed,gunplaySeekingAmmo,items,(unsigned)nodes.size(),nodes.size()>=8192,supported,inactive,cooling,tooHigh,wrongPalace,eligible,(void*)gunplayAmmoObject,gunplayAmmoPosition[0],gunplayAmmoPosition[1],gunplayAmmoPosition[2]);
    fprintf(logfile,"GUNPLAY health-resupply ms=%lu needed=%d seeking=%d hp=%d maximum=%d items=%u eligible=%u object=%p target=%.3f,%.3f,%.3f inputOnly=1\n",
        elapsed,healthNeeded,gunplaySeekingHealth,hp,hpMaximum,healthItems,eligibleHealth,(void*)gunplayHealthObject,
        gunplayHealthPosition[0],gunplayHealthPosition[1],gunplayHealthPosition[2]);
    if(needed && gunplayResupplyDiagnosticRows>=gunplayResupplyDiagnosticRowLimit && !gunplayResupplyDiagnosticLimitLogged){
        gunplayResupplyDiagnosticLimitLogged=true;
        fprintf(logfile,"GUNPLAY resupply-diagnostic-limit ms=%lu rows=%lu\n",elapsed,gunplayResupplyDiagnosticRows);
    }
}
static void gunplayUpdateHealthPickupAscent(BYTE* data,BYTE* player,BYTE* unit,DWORD elapsed) {
    using reborn::pveqa::NativePickupAscent;
    if(!gunplayNaturalPve)return;
    if((gunplayHealthPickupAscent.phase==NativePickupAscent::Phase::Complete||
        gunplayHealthPickupAscent.phase==NativePickupAscent::Phase::Failed)&&
       !gunplayHealthPickupAscent.needsRelease()){
        if(gunplayHealthPickupAscentObject)
            gunplayHealthPickupAscentFinishedObject=gunplayHealthPickupAscentObject;
        gunplayHealthPickupAscent.reset();gunplayHealthPickupAscentObject=nullptr;
        gunplayHealthPickupAscentLogPhase=-1;
    }
    if(!gunplayHealthPickupAscent.engaged()&&gunplaySeekingHealth&&gunplayHealthObject&&
       gunplayHealthObject!=gunplayHealthPickupAscentFinishedObject&&player&&unit&&
       gunplayPlayerAlive(player)&&!nativeMatchEnded&&!gunplayCancerAscent.needsInput()){
        float raw[3]={};BYTE* node=*(BYTE**)(unit+4);
        if(node){gunplayPosition(node,raw);reborn::pveqa::Point origin{raw[0],raw[1],raw[2]};
            reborn::pveqa::Point goal{gunplayHealthPosition[0],gunplayHealthPosition[1],gunplayHealthPosition[2]};
            if(gunplayHealthPickupAscent.begin(origin,goal,elapsed)){
                gunplayHealthPickupAscentObject=gunplayHealthObject;
                fprintf(logfile,"GUNPLAY health-ascent-start ms=%lu object=%p inputOnly=1 positionWrites=0 hpWrites=0 target=%.3f,%.3f,%.3f origin=%.3f,%.3f,%.3f\n",
                    elapsed,(void*)gunplayHealthPickupAscentObject,goal.x,goal.y,goal.z,origin.x,origin.y,origin.z);
            }
        }
    }
    if(!gunplayHealthPickupAscent.needsInput())return;
    if(!player||!unit||!gunplayPlayerAlive(player)||nativeMatchEnded)gunplayHealthPickupAscent.fail(elapsed);
    float raw[3]={NAN,NAN,NAN};BYTE* node=unit?*(BYTE**)(unit+4):nullptr;
    if(node)gunplayPosition(node,raw);
    reborn::pveqa::Point origin{raw[0],raw[1],raw[2]};
    int before=(int)gunplayHealthPickupAscent.phase;
    auto request=gunplayHealthPickupAscent.update(origin,elapsed);
    // These are the ordinary DirectInput movement bindings; all navigation
    // remains driven by the observed actor transform and native collision.
    data[0x39]=request.jump?0x80:0;data[0x12]=request.jetpack?0x80:0;
    data[0x11]=request.forward?0x80:0;data[0x1f]=data[0x1e]=data[0x20]=0;
    int after=(int)gunplayHealthPickupAscent.phase;
    if(after!=gunplayHealthPickupAscentLogPhase||before!=after){
        gunplayHealthPickupAscentLogPhase=after;
        fprintf(logfile,"GUNPLAY health-ascent ms=%lu phase=%d attempts=%u inputOnly=1 positionWrites=0 hpWrites=0 position=%.3f,%.3f,%.3f target=%.3f,%.3f,%.3f jump=%d jetpack=%d forward=%d complete=%d failed=%d\n",
            elapsed,after,gunplayHealthPickupAscent.jumpAttempts,origin.x,origin.y,origin.z,
            gunplayHealthPickupAscent.goal.x,gunplayHealthPickupAscent.goal.y,gunplayHealthPickupAscent.goal.z,
            request.jump,request.jetpack,request.forward,request.complete,request.failed);
    }
}
static void gunplayFindPortal(BYTE* manager,DWORD elapsed) {
    // Once the native Cancer ascent has started, region classification can
    // briefly leave the portal polygon while the actor is airborne. Keep the
    // ascent's input owner alive until it reaches the upper waypoint; letting
    // this per-tick route scan reset it feeds a zero-position cancellation
    // sample and strands the natural run below the ramp.
    if(gunplayNaturalPve && localProfile.scene==1 && !nativeMatchEnded &&
       gunplayCancerAscent.active()){
        gunplaySeekingPortal=true;
        gunplayPortalIndex=-1;
        gunplayCancerAscentRouteReady=true;
        auto target=reborn::pveqa::CancerAscent::waypoint();
        gunplayPortalPosition[0]=target.x;
        gunplayPortalPosition[1]=target.y;
        gunplayPortalPosition[2]=target.z;
        return;
    }
    gunplaySeekingPortal=false;gunplayPortalIndex=-1;
    if(localProfile.scene!=1 || (gunplaySeekingAmmo && gunplayRoutePalace<0) || *(int*)(manager+280)!=33){gunplayResetCancerAscentRoute(elapsed);return;}
    BYTE* player=*(BYTE**)(manager+28);BYTE* unit=player?*(BYTE**)(player+172):nullptr;
    BYTE* target=gunplayPveTargetWrapper?*(BYTE**)(gunplayPveTargetWrapper+20):nullptr;if(!unit || (!target && gunplayRoutePalace<0)){gunplayResetCancerAscentRoute(elapsed);return;}
    float origin[3]={},destination[3]={};gunplayPosition(*(BYTE**)(unit+4),origin);
    if(target)gunplayPosition(*(BYTE**)(target+4),destination);
    int from=gunplayPalace(manager,origin),to=gunplayPalace(manager,destination);
    if(gunplayRoutePalace>=0){
        gunplaySeekingAmmo=false;
        if(!gunplayRouteReturning && from==gunplayRoutePalace){gunplayRouteReturning=true;++gunplayRouteStep;fprintf(logfile,"GUNPLAY routevisit ms=%lu palace=%d step=%d\n",elapsed,from,gunplayRouteStep);}
        if(gunplayRouteReturning && from==-1){gunplayRouteReturning=false;++gunplayRouteStep;fprintf(logfile,"GUNPLAY routereturn ms=%lu palace=%d step=%d\n",elapsed,gunplayRoutePalace,gunplayRouteStep);}
        to=gunplayRouteReturning?-1:gunplayRoutePalace;
    }
    int selected=reborn::pveqa::nextPortal(from,to);if(selected<0){gunplayResetCancerAscentRoute(elapsed);return;}
    BYTE** portals=*(BYTE***)(manager+272);if(!portals){gunplayResetCancerAscentRoute(elapsed);return;}
    gunplayPortalIndex=selected;
    gunplayPosition(portals[selected],gunplayPortalPosition);gunplaySeekingPortal=true;
    float nativePortal[3]={};memcpy(nativePortal,gunplayPortalPosition,sizeof(nativePortal));
    bool ascentRoute=from==3 && selected==24 && !gunplayDisableCancerWalk;
    if(!ascentRoute)gunplayResetCancerAscentRoute(elapsed);
    else {
        if(gunplayCancerAscentResetPending && !gunplayCancerAscent.needsRelease()){
            // Preserve a failed ascent until its ordinary Cancer walk has
            // returned the actor to the launch gate. Resetting it here would
            // erase the retry's leave-and-return requirement on a transient
            // route change.
            if(gunplayCancerAscent.phase!=reborn::pveqa::CancerAscent::Phase::Failed){
                gunplayCancerAscent.reset();gunplayCancerAscentPosition.reset();
                gunplayCancerAscentSampleState=-1;
            }
            gunplayCancerAscentResetPending=false;
        }
        gunplayCancerAscentRouteReady=true;
    }
    // A different palace is reached through the same Cancer return pad as the
    // city. Combat navigation must recover the lower floor for either route.
    if(from==3 && selected==24){
        reborn::pveqa::Point current={origin[0],origin[1],origin[2]};
        // Remember a native departure from the launch window even if a brief
        // route reset changes CancerWalk's current waypoint.
        gunplayCancerAscent.observeRetryPosition(current);
        bool descending=gunplayCancerLowerRoundtrip && !gunplayCancerLowerReached;
        if(descending){
            if(!gunplayCancerDescentStarted){gunplayCancerDescentStarted=true;fprintf(logfile,"GUNPLAY cancerdescent ms=%lu inputOnly=1 origin=%.3f,%.3f,%.3f\n",elapsed,origin[0],origin[1],origin[2]);}
            auto lower=reborn::pveqa::cancer_path0403[0];
            if(current.y<3 && reborn::pveqa::horizontalSquared(current,lower)<=1){
                gunplayCancerLowerReached=true;descending=false;
                fprintf(logfile,"GUNPLAY cancerlower ms=%lu inputOnly=1 origin=%.3f,%.3f,%.3f\n",elapsed,origin[0],origin[1],origin[2]);
            }else {gunplayPortalPosition[0]=lower.x;gunplayPortalPosition[1]=lower.y;gunplayPortalPosition[2]=lower.z;gunplayPortalIndex=-1;}
        }
        if(!descending && !gunplayDisableCancerWalk){
            if(gunplayCancerWalk.path<0 && gunplayCancerWalk.begin(current))
                fprintf(logfile,"GUNPLAY cancerwalk ms=%lu path=%s nodes=%u inputOnly=1\n",elapsed,reborn::pveqa::cancerPaths[gunplayCancerWalk.path].name,(unsigned)reborn::pveqa::cancerPaths[gunplayCancerWalk.path].count);
            bool ascentRetryReturning=false;
            reborn::pveqa::Point ascentRetryTarget{};
            if(gunplayCancerWalk.path==2 && gunplayCancerWalk.step==2){
                ascentRetryTarget=gunplayCancerWalk.target();
                ascentRetryReturning=gunplayCancerAscent.retryReturnTarget(current,&ascentRetryTarget);
            }
            unsigned step=(unsigned)gunplayCancerWalk.step;
            if(!ascentRetryReturning && gunplayCancerWalk.advance(current)){
                fprintf(logfile,"GUNPLAY cancerwaypoint ms=%lu path=%s step=%u origin=%.3f,%.3f,%.3f\n",elapsed,reborn::pveqa::cancerPaths[gunplayCancerWalk.path].name,step,origin[0],origin[1],origin[2]);
                if(gunplayCancerWalk.path==2 && step==2 && gunplayCancerWalk.step==3)gunplayResetCancerAscentRoute(elapsed);
            }
            if(gunplayCancerWalk.active()){
                auto next=ascentRetryReturning?ascentRetryTarget:gunplayCancerWalk.target();
                bool underneath=current.y<3 && next.y-current.y>1.5f && reborn::pveqa::horizontalSquared(current,next)<=1;
                if(!underneath)gunplayCancerRampStallAt=0;
                else if(!gunplayCancerRampStallAt)gunplayCancerRampStallAt=elapsed;
                else if(elapsed-gunplayCancerRampStallAt>=3000){
                    int previous=gunplayCancerWalk.path;
                    if(gunplayCancerWalk.recoverUnderRamp(current)){
                        fprintf(logfile,"GUNPLAY cancerfallback ms=%lu previous=%s path=path0403 waypoint=%u inputOnly=1 origin=%.3f,%.3f,%.3f\n",elapsed,reborn::pveqa::cancerPaths[previous].name,step,origin[0],origin[1],origin[2]);
                        gunplayCancerRampStallAt=0;
                    }
                }
            }
            if(gunplayCancerWalk.active()){
                auto next=ascentRetryReturning?ascentRetryTarget:gunplayCancerWalk.target();
                gunplayPortalPosition[0]=next.x;gunplayPortalPosition[1]=next.y;gunplayPortalPosition[2]=next.z;gunplayPortalIndex=-1;
            }else if(gunplayCancerWalk.path>=0 && gunplayCancerWalk.step==reborn::pveqa::cancerPaths[gunplayCancerWalk.path].count && step!=(unsigned)gunplayCancerWalk.step)
                fprintf(logfile,"GUNPLAY cancerwalkcomplete ms=%lu path=%s origin=%.3f,%.3f,%.3f\n",elapsed,reborn::pveqa::cancerPaths[gunplayCancerWalk.path].name,origin[0],origin[1],origin[2]);
        }
        if(gunplayCancerJumpAt && elapsed-gunplayCancerJumpAt<5000 && elapsed-gunplayCancerJumpSampleAt>=100){
            gunplayCancerJumpSampleAt=elapsed;
            fprintf(logfile,"GUNPLAY cancergaptrajectory ms=%lu origin=%.3f,%.3f,%.3f canInteract=%u firstPerson=%u\n",elapsed,origin[0],origin[1],origin[2],player[392],player[394]);
        }
    }else {gunplayCancerWalk.reset();gunplayResetCancerAscentRoute(elapsed);gunplayCancerJumpAt=0;gunplayCancerLandingAt=0;gunplayCancerRampStallAt=0;}
    static DWORD lastLog=0;if(elapsed-lastLog>=1000){lastLog=elapsed;
        float dx=origin[0]-nativePortal[0],dy=origin[1]-nativePortal[1],dz=origin[2]-nativePortal[2];
        fprintf(logfile,"GUNPLAY portalroute ms=%lu city=%d palace=%d from=%d to=%d index=%d enabled=%u canInteract=%u distance3d=%.3f origin=%.3f,%.3f,%.3f target=%.3f,%.3f,%.3f\n",elapsed,from==-1,from==-1?to:from,from,to,selected,portals[selected][220],player[392],sqrtf(dx*dx+dy*dy+dz*dz),origin[0],origin[1],origin[2],nativePortal[0],nativePortal[1],nativePortal[2]);
        if(gunplayPortalIndex<0)fprintf(logfile,"GUNPLAY walkroute ms=%lu from=%d target=%.3f,%.3f,%.3f origin=%.3f,%.3f,%.3f\n",elapsed,from,gunplayPortalPosition[0],gunplayPortalPosition[1],gunplayPortalPosition[2],origin[0],origin[1],origin[2]);}
}
static void gunplayCommand(void* command,bool authority,bool after) {
    if(!gunplayStart)return;
    BYTE* bytes=(BYTE*)command;WORD code=*(WORD*)(bytes+4);
    if(reborn::SoundLoadingFix::qaPlaybackObserver && code==2114)
        fprintf(logfile,"COMBATQA npc_action ms=%lu authority=%d after=%d kind=%u npc=%u killer=%u\n",
            GetTickCount()-gunplayStart,authority,after,bytes[16],*(WORD*)(bytes+18),bytes[96]);
    if(code==2104 || code==2106 || code==2107 || code==2108){
        if(!after)gunplayActiveCommand=++gunplayCommandSequence;
        fprintf(logfile,"GUNPLAY command ms=%lu code=%u kind=%u authority=%d after=%d command=%lu timestamp=%d shooter=%u\n",GetTickCount()-gunplayStart,code,bytes[24],authority,after,gunplayActiveCommand,*(int*)(bytes+12),bytes[16]);
        if(code==2104 && bytes[24]==0 && !after){float* origin=(float*)(bytes+52);float* angles=(float*)(bytes+64);fprintf(logfile,"GUNPLAY firecommand ms=%lu command=%lu timestamp=%d authority=%d origin=%.6f,%.6f,%.6f angles=%.6f,%.6f,%.6f\n",GetTickCount()-gunplayStart,gunplayActiveCommand,*(int*)(bytes+12),authority,origin[0],origin[1],origin[2],angles[0],angles[1],angles[2]);}
        if(after)gunplayActiveCommand=0;
    }
}
static void (__thiscall* gunplayOriginalAuthorityCommand)(void*,void*,void*,void*);
static void __fastcall gunplayAuthorityCommand(void* logic,void*,void* command,void* arg3,void* arg4) {
    DWORD previous=gunplayActiveCommand;
    gunplayCommand(command,true,false);
    gunplayOriginalAuthorityCommand(logic,command,arg3,arg4);
    gunplayCommand(command,true,true);
    gunplayActiveCommand=previous;
}
static void** gunplayRenderDeviceTable;
static D3DMATRIX gunplayPerspective;
static HRESULT (WINAPI* gunplayOriginalTransform)(IDirect3DDevice9*,D3DTRANSFORMSTATETYPE,const D3DMATRIX*);
static void gunplayRestoreHooks() {
    unsigned devices=0;
    if(gunplayMouseDevice){*(void***)gunplayMouseDevice=gunplayMouseOriginalTable;gunplayMouseDevice=nullptr;++devices;}
    if(gunplayKeyboardDevice){*(void***)gunplayKeyboardDevice=gunplayKeyboardOriginalTable;gunplayKeyboardDevice=nullptr;++devices;}
    reborn::solo::tickOrder.restore();
    if(gunplayLogicTable){*(void***)gunplayLogicObject=gunplayLogicOriginalTable;gunplayLogicTable=nullptr;}
    if(gunplayRenderDeviceTable){
        DWORD old=0;VirtualProtect(gunplayRenderDeviceTable+44,sizeof(void*),PAGE_READWRITE,&old);
        gunplayRenderDeviceTable[44]=(void*)gunplayOriginalTransform;
        VirtualProtect(gunplayRenderDeviceTable+44,sizeof(void*),old,&old);gunplayRenderDeviceTable=nullptr;
    }
    if(devices){fprintf(logfile,"GUNPLAY cleanup restored devices=%u beforeNativeDestroy=1\n",devices);fflush(logfile);}
}
static HRESULT WINAPI gunplayTransform(IDirect3DDevice9* device,D3DTRANSFORMSTATETYPE state,const D3DMATRIX* matrix) {
    if(state==D3DTS_PROJECTION && matrix && fabs(matrix->_34)>0.5f && fabs(matrix->_44)<0.01f)gunplayPerspective=*matrix;
    return gunplayOriginalTransform(device,state,matrix);
}
[[maybe_unused]] static bool gunplayCapture(int phase) {
    char folder[MAX_PATH]="offline_dev/analysis/gunplay-20261109",path[MAX_PATH];GetEnvironmentVariableA("REBORN_GUNPLAY_CASE",folder,sizeof(folder));sprintf_s(path,"%s/frame-%lu-%d.bmp",folder,GetCurrentProcessId(),phase);
    return qaCaptureD3D9(logfile,qaCaptureDevice,"gunplay",[&](FILE** file){return fopen_s(file,path,"wb");});
}
static int gunplayPhase(DWORD elapsed) {
    const DWORD ends[]={1000,2000,3000,4000,5000,7000,7400,8400,9400,9800,10800,11800,12200,13000,13400,14500,18000};
    int phase=0;while(phase<16 && elapsed>=ends[phase])++phase;return phase;
}
static HRESULT WINAPI gunplayDeviceState(void* device,DWORD size,void* data) {
    if(!data)return E_POINTER;
    memset(data,0,size);
    if(*(void***)device==gunplayMouseTable && size>=16) {
        DWORD elapsed=GetTickCount()-gunplayStart;++gunplayPolls;
        if(gunplayPveTarget){
            BYTE* player=*(BYTE**)(gunplayVisibleManager+28);
            BYTE* unit=player?*(BYTE**)(player+172):nullptr;
            bool alive=!gunplayNaturalPve || gunplayPlayerAlive(player);
            if(gunplayNaturalPve && alive)gunplayUpdateNaturalSlot(unit,elapsed);
            bool active=elapsed>=5000 && (gunplayNaturalPve || elapsed<23000) && !nativeMatchEnded && alive &&
                (!gunplaySupportedEncounter || gunplayEncounterPlaced);
            gunplayStage=elapsed<5000?0:active?3:16;
            if(gunplayFirstPerson && player && !player[394] && elapsed>=2000 && elapsed<5000 && elapsed%500<100)
                ((BYTE*)data)[14]=0x80;
            if(gunplayPveScope && !gunplayScopeTrack && elapsed>=4000 && elapsed<4250)((BYTE*)data)[13]=0x80;
            if(gunplayScopeTrack && alive && !nativeMatchEnded && elapsed>=4000 && elapsed<23000){
                // Reopen through the native button binding after reload closes
                // the scope. Leave a released sample between bounded requests.
                static DWORD pressedUntil=0,nextRequest=0;
                BYTE* weapon=unit?*(BYTE**)(unit+144+4*gunplayFixtureSlot):nullptr;
                if(*(int*)(battleSystem+3904)==0 && weapon && ~**(int**)(weapon+924)>0 && elapsed>=nextRequest){
                    pressedUntil=elapsed+100;nextRequest=elapsed+500;
                    fprintf(logfile,"GUNPLAY scoperequest ms=%lu inputOnly=1\n",elapsed);
                }
                if(elapsed<pressedUntil)((BYTE*)data)[13]=0x80;
            }
            if(gunplayNaturalPve && elapsed>=3500){
                static bool previouslyFirstPerson=false,previousCameraRequest=false;
                static int cameraState=-1;
                if(player && cameraState!=player[394]){cameraState=player[394];fprintf(logfile,"GUNPLAY camerastate ms=%lu firstPerson=%d\n",elapsed,cameraState);}
                if(player && player[394])previouslyFirstPerson=true;
                if(gunplayCameraCycleAt && player && !player[394])gunplayCameraCycleObserved=true;
                if(gunplayCameraCycleObserved && player && player[394] && !gunplayCameraCycleDone){
                    gunplayCameraCycleDone=true;fprintf(logfile,"GUNPLAY cameracyclecomplete ms=%lu inputOnly=1\n",elapsed);}
                bool request=unit && !player[394] && (~**(int**)(unit+132))>0 && elapsed%1500<250;
                // A teleport can skip the old fixed 200ms window. Start on an
                // eligible native sample and retry a press/release until observed.
                if(gunplayCameraCycle && unit && elapsed>=20000 && player[394] && (~**(int**)(unit+132))>0 && !gunplayCameraCycleAt){
                    gunplayCameraCycleAt=elapsed;fprintf(logfile,"GUNPLAY cameracycle ms=%lu inputOnly=1\n",elapsed);}
                if(gunplayCameraCycleAt && !gunplayCameraCycleObserved && elapsed-gunplayCameraCycleAt<10000 &&
                   (elapsed-gunplayCameraCycleAt)%1500<200)request=true;
                if(request){((BYTE*)data)[14]=0x80;
                    if(!previousCameraRequest)fprintf(logfile,"GUNPLAY camerarequest ms=%lu restoration=%d\n",elapsed,previouslyFirstPerson);}
                previousCameraRequest=request;}
            bool preaim=gunplayScopeTrack && elapsed>=3600 && elapsed<5000;
            if((active || preaim) && (gunplayPveTargetWrapper || gunplaySeekingAmmo || gunplaySeekingHealth || gunplaySeekingPortal)){BYTE* targetUnit=gunplayPveTargetWrapper?*(BYTE**)(gunplayPveTargetWrapper+20):nullptr;
                if(unit && (gunplaySeekingAmmo || gunplaySeekingHealth || gunplaySeekingPortal || (targetUnit && (~**(int**)(targetUnit+136))>0))){float origin[3]={},target[3]={};gunplayPosition(*(BYTE**)(unit+4),origin);if(gunplaySeekingHealth){memcpy(target,gunplayHealthPosition,12);target[1]+=1.0f;}else if(gunplaySeekingAmmo){memcpy(target,gunplayAmmoPosition,12);target[1]+=1.0f;}else if(gunplaySeekingPortal){memcpy(target,gunplayPortalPosition,12);target[1]+=1.0f;}else if(!gunplayTargetAimPoint(targetUnit,target))return S_OK;
                    if(gunplayNativeMuzzleOrigin && gunplayMuzzleObserved){
                        float heading=*(float*)(player+296)*.01745329252f;
                        origin[0]+=gunplayMuzzleLocalOffset[0]*cosf(heading)+gunplayMuzzleLocalOffset[2]*sinf(heading);
                        origin[1]+=gunplayMuzzleLocalOffset[1];
                        origin[2]+=-gunplayMuzzleLocalOffset[0]*sinf(heading)+gunplayMuzzleLocalOffset[2]*cosf(heading);
                    }else origin[1]+=gunplayScopeTrack?gunplayScopeAimOriginHeight:1.2f;
                    float dx=target[0]-origin[0],dy=target[1]-origin[1],dz=target[2]-origin[2];gunplayTargetDistance=sqrtf(dx*dx+dz*dz);float yaw=atan2f(dx,dz)*57.2957795f,pitch=-atan2f(dy,gunplayTargetDistance)*57.2957795f;
                    int scope=*(int*)(battleSystem+3904);float scale=*(float*)(battleSystem+4932)*(scope?(*(float*)(battleSystem+5040)*(scope==1?.25f:.15f)+.1f):(*(float*)(battleSystem+5036)*.8f+.2f));
                    ((LONG*)data)[0]=(LONG)roundf(gunplayAngleDifference(yaw,*(float*)(player+296))/scale);((LONG*)data)[1]=(LONG)roundf(gunplayAngleDifference(pitch,*(float*)(player+292))/scale);
                    if(gunplayScopeTrack){
                        static DWORD lastAimSample=0;
                        if(elapsed-lastAimSample>=500){lastAimSample=elapsed;
                            fprintf(logfile,"GUNPLAY scopeaim ms=%lu target=%lu scope=%d origin=%.5f,%.5f,%.5f aimPoint=%.5f,%.5f,%.5f wanted=%.5f,%.5f current=%.5f,%.5f scale=%.6f input=%ld,%ld muzzleObserved=%d\n",
                                elapsed,gunplayPveTargetId,scope,origin[0],origin[1],origin[2],target[0],target[1],target[2],pitch,yaw,*(float*)(player+292),*(float*)(player+296),scale,((LONG*)data)[0],((LONG*)data)[1],gunplayNativeMuzzleOrigin && gunplayMuzzleObserved);}
                    }
                    BYTE* weapon=*(BYTE**)(unit+144+4*(gunplayNaturalPve && gunplayNaturalSlot>=0?gunplayNaturalSlot:gunplayFixtureSlot));DWORD index=weapon?*(DWORD*)(weapon+888):0xffffffff;
                    // The retail sniper rows 44..46 fire once per native
                    // press; releasing between bounded QA shots is needed
                    // even when a particular model keeps its scope open
                    // through the reload cycle.
                    bool semiauto=(index>=14 && index<=18) || index==24 || index==25 ||
                        (index>=44 && index<=46) || index==0;
                    bool trigger=semiauto?elapsed%1250<250:(!gunplayNaturalPve || elapsed%1250<1000);
                    bool lineClear=!gunplaySupportedEncounter || reborn::gunplayqa::weaponLineClear(
                        {origin[0],origin[1],origin[2]},{target[0],target[1],target[2]},
                        gunplayEncounterTriangles.data(),gunplayEncounterTriangles.size());
                    bool scopeReady=!gunplayScopeTrack || (lineClear && scope==1 && !((BYTE*)data)[13] &&
                        fabsf(gunplayAngleDifference(yaw,*(float*)(player+296)))<=gunplayScopeAimTolerance &&
                        fabsf(gunplayAngleDifference(pitch,*(float*)(player+292)))<=gunplayScopeAimTolerance);
                    if(active && scopeReady && !gunplaySeekingAmmo && !gunplaySeekingHealth && !gunplaySeekingPortal && (!gunplayNaturalPve || elapsed-gunplayNaturalSelectAt>=200) && trigger &&
                       !(gunplayNaturalPve && localProfile.scene==0 && gunplayCombatProgress.active && gunplayCombatProgressInput.suppressFire))((BYTE*)data)[12]=0x80;}
            }
            static bool lastPveFire=false;bool firing=((BYTE*)data)[12]!=0;
            if(firing!=lastPveFire){fprintf(logfile,"GUNPLAY pveinput ms=%lu firing=%d dx=%ld dy=%ld\n",elapsed,firing,((LONG*)data)[0],((LONG*)data)[1]);lastPveFire=firing;}
            return S_OK;
        }
        int phase=gunplayPhase(elapsed);
        bool first=phase!=gunplayStage;gunplayStage=phase;
        // This replaces only the physical DirectInput sample. All native
        // device parsing, bindings, camera, fire and collision code still runs.
        if((phase==1 || phase==2 || phase==7 || phase==8 || phase==10 || phase==11) && first){bool forward=phase==1 || phase==7 || phase==10;((LONG*)data)[0]=forward?16:-16;((LONG*)data)[1]=forward?-8:8;}
        if(phase==3 || phase==15)((BYTE*)data)[12]=0x80;
        if(phase==6 || phase==9 || phase==12)((BYTE*)data)[13]=0x80;
        if(phase==14)((BYTE*)data)[14]=0x80;
        extern LONGLONG qaLastMousePollQpc;
        { LARGE_INTEGER pollQpc={}; QueryPerformanceCounter(&pollQpc); qaLastMousePollQpc=pollQpc.QuadPart; }
        if(first && (((LONG*)data)[0] || ((LONG*)data)[1] || ((BYTE*)data)[12] || ((BYTE*)data)[13] || ((BYTE*)data)[14])){
            extern LONGLONG qaPendingInputQpc; extern int qaPendingInputPhase;
            qaPendingInputQpc=qaLastMousePollQpc;qaPendingInputPhase=phase;
        }
        if(first)fprintf(logfile,"GUNPLAY input ms=%lu phase=%d dx=%ld dy=%ld buttons=%02x,%02x,%02x\n",elapsed,phase,((LONG*)data)[0],((LONG*)data)[1],((BYTE*)data)[12],((BYTE*)data)[13],((BYTE*)data)[14]);
    }
    else if(*(void***)device==gunplayKeyboardTable && size>=256){
        if(gunplayPveTarget){DWORD elapsed=GetTickCount()-gunplayStart;BYTE* player=*(BYTE**)(gunplayVisibleManager+28);BYTE* unit=player?*(BYTE**)(player+172):nullptr;BYTE* weapon=unit?*(BYTE**)(unit+144+4*gunplayFixtureSlot):nullptr;
            if(!gunplayNaturalPve && gunplayFixtureSlot && elapsed>=2000 && elapsed<3500 && elapsed%500<150)
                ((BYTE*)data)[0x02+gunplayFixtureSlot]=0x80;
            // Pulse and release the native R binding so either edge can drive
            // reload; a permanently held key is not a valid reload fixture.
            if(elapsed>=5000 && (gunplayNaturalPve || elapsed<23000) && !nativeMatchEnded &&
               (!gunplayNaturalPve || gunplayPlayerAlive(player))){
                if(!gunplayNaturalPve && elapsed%2000<250 && weapon && (~**(int**)(weapon+924))==0)((BYTE*)data)[0x13]=0x80;
            if(gunplayNaturalPve && unit && (gunplayPveTargetWrapper || gunplaySeekingAmmo || gunplaySeekingHealth || gunplaySeekingPortal)){
                    bool cameraCycling=gunplayCameraCycle && elapsed>=20000 && !gunplayCameraCycleDone;
                    if(gunplaySeekingPortal && !gunplaySeekingHealth && gunplayPortalIndex>=0 && !cameraCycling && player[392] && elapsed%1500<250){((BYTE*)data)[0x14]=0x80;
                        static DWORD lastInteraction=0;if(elapsed-lastInteraction>=1000){lastInteraction=elapsed;fprintf(logfile,"GUNPLAY portalinput ms=%lu index=%d\n",elapsed,gunplayPortalIndex);}}
                    int wanted=gunplayUpdateNaturalSlot(unit,elapsed);
                    if(wanted>=0 && wanted<4 && elapsed-gunplayNaturalSelectAt<150)((BYTE*)data)[0x02+wanted]=0x80;
                    BYTE* selected=wanted>=0 && wanted<4?*(BYTE**)(unit+144+wanted*4):nullptr;
                    int selectedIndex=selected?(int)*(DWORD*)(selected+888):-1;
                    if(reborn::cooperativeqa::firearmIndex(selectedIndex) && elapsed%2000<250 &&
                       (~**(int**)(selected+924))<=0 && (~**(int**)(selected+936))>0)((BYTE*)data)[0x13]=0x80;
                    bool noFirearms=gunplayNeedsAmmo(unit);
                    float distance=(gunplaySeekingAmmo || gunplaySeekingHealth || gunplaySeekingPortal)?.25f:noFirearms?1.5f:5.0f;
                    static bool navigationReady=false,escapeRight=false;
                    static float progressPosition[3]={};static DWORD progressAt=0,escapeAt=0;
                    float position[3]={};gunplayPosition(*(BYTE**)(unit+4),position);
                    float dx=position[0]-progressPosition[0],dz=position[2]-progressPosition[2];
                    if(!navigationReady || dx*dx+dz*dz>.5625f){navigationReady=true;memcpy(progressPosition,position,12);progressAt=elapsed;}
                    if(gunplayTargetDistance>distance && elapsed-progressAt>3000 && (!escapeAt || elapsed-escapeAt>4500)){
                        escapeAt=elapsed;escapeRight=!escapeRight;
                        fprintf(logfile,"GUNPLAY naturalescape ms=%lu right=%d position=%.3f,%.3f,%.3f distance=%.3f\n",elapsed,escapeRight,position[0],position[1],position[2],gunplayTargetDistance);
                    }
                    DWORD escapeTime=elapsed-escapeAt;
                    if(escapeAt && escapeTime<4000){
                        if(escapeTime<800)((BYTE*)data)[0x1f]=0x80;
                        else {((BYTE*)data)[escapeRight?0x20:0x1e]=0x80;if(escapeTime>=2500)((BYTE*)data)[0x11]=0x80;}
                        if(escapeTime%1600<220)((BYTE*)data)[0x39]=0x80;
                    }else{
                        if(gunplayTargetDistance>distance)((BYTE*)data)[0x11]=0x80;
                        else if(!gunplaySeekingAmmo && !gunplaySeekingHealth && !gunplaySeekingPortal && gunplayTargetDistance<1.0f)((BYTE*)data)[0x1f]=0x80;
                        if(!gunplaySeekingPortal && !gunplaySeekingHealth && elapsed%6000>4000)((BYTE*)data)[(elapsed/6000)%2?0x1e:0x20]=0x80;
                        if(!gunplaySeekingPortal && !gunplaySeekingHealth && elapsed%4000<250)((BYTE*)data)[0x39]=0x80;
                    }
                    if(localProfile.scene==0 && gunplayCombatProgress.active && gunplayCombatProgressInput.recovery){
                        // Release forward/back pressure and take a real native
                        // sidestep; own displacement is not target progress.
                        ((BYTE*)data)[0x11]=0;((BYTE*)data)[0x1f]=0;((BYTE*)data)[0x39]=0;
                        ((BYTE*)data)[0x1e]=gunplayCombatProgressInput.left?0x80:0;
                        ((BYTE*)data)[0x20]=gunplayCombatProgressInput.right?0x80:0;
                    }
                    gunplayNaturalWalkingInput((BYTE*)data,player,unit,elapsed);
                    // ECD sampling shows no upper floor between the platform
                    // and the return pad. Use retail SPACE then airborne E.
                    if(!gunplayCancerAscent.engaged() && gunplayCancerWalk.path>=0 && !gunplayCancerWalk.active() && gunplaySeekingPortal &&
                       gunplayPortalIndex==24 && !gunplayCancerJumpAt && position[1]>4 &&
                       position[2]>=86.5f && position[2]<88 && fabsf(position[0]-239.4f)<2){
                        gunplayCancerJumpAt=elapsed;
                        fprintf(logfile,"GUNPLAY cancergapjump ms=%lu inputOnly=1 origin=%.3f,%.3f,%.3f\n",elapsed,position[0],position[1],position[2]);
                    }
                    if(!gunplayCancerAscent.engaged() && gunplayCancerJumpAt){DWORD jumpTime=elapsed-gunplayCancerJumpAt;
                        if(jumpTime<200)((BYTE*)data)[0x39]=0x80;
                        if(jumpTime>=250 && jumpTime<450)((BYTE*)data)[0x12]=0x80;
                        // Flying retains forward momentum and rejects the portal
                        // interaction. Release forward before the pad and toggle
                        // E again so native gravity can land the actor on it.
                        if(!gunplayCancerLandingAt && position[2]>=92.7f && position[1]>5.8f){
                            gunplayCancerLandingAt=elapsed;
                            fprintf(logfile,"GUNPLAY cancergaplanding ms=%lu inputOnly=1 origin=%.3f,%.3f,%.3f\n",elapsed,position[0],position[1],position[2]);
                        }
                        if(gunplayCancerLandingAt){
                            ((BYTE*)data)[0x11]=0;
                            if(elapsed-gunplayCancerLandingAt<200)((BYTE*)data)[0x12]=0x80;
                        }
                    }
                    // Recover only the observed path0403 waypoint-2 height
                    // break. SPACE and E are emitted through this native key
                    // sample; the mouse path above continues aiming at the
                    // original waypoint and the route keeps its strict gate.
                    reborn::pveqa::Point ascentPosition={position[0],position[1],position[2]};
                    reborn::pveqa::Point ascentGoal=reborn::pveqa::cancer_path0403[2];
                    bool ascentUnderRamp=gunplayNaturalPve && !nativeMatchEnded && !gunplayHealthPickupAscent.engaged() && gunplaySeekingPortal &&
                        gunplayPortalIndex<0 && gunplayCancerWalk.path==2 && gunplayCancerWalk.active() &&
                        gunplayCancerWalk.step==2 && ascentPosition.y<3.0f &&
                        ascentGoal.y-ascentPosition.y>reborn::pveqa::CancerAscent::waypointHeightTolerance &&
                        reborn::pveqa::horizontalSquared(ascentPosition,reborn::pveqa::CancerAscent::launchWaypoint())<=4.0f;
                    if(ascentUnderRamp && gunplayCancerAscent.begin(2,2,ascentPosition,elapsed)){
                        gunplayCancerAscentPosition.reset();
                        gunplayCancerAscentPosition.remember(ascentPosition,elapsed);
                        gunplayCancerAscentSampleState=-1;
                        gunplayCancerJumpAt=0;gunplayCancerLandingAt=0;
                        fprintf(logfile,"GUNPLAY cancerascentstart ms=%lu inputOnly=1 path=path0403 waypoint=2 origin=%.3f,%.3f,%.3f target=%.3f,%.3f,%.3f\n",elapsed,position[0],position[1],position[2],ascentGoal.x,ascentGoal.y,ascentGoal.z);
                    }
                }
            }
        }
        else if(!gunplayNaturalPve && gunplayPhase(GetTickCount()-gunplayStart)==4)((BYTE*)data)[0x13]=0x80; // DirectInput DIK_R; native reload binding.
        // Keep cancellation/toggle-release progressing even if the target
        // vanished, portal routing stopped, or native settlement began.
        // This must run after the ordinary input gates have stopped emitting.
        if(gunplayNaturalPve && gunplayCancerAscent.needsInput()){
            DWORD elapsed=GetTickCount()-gunplayStart;
            BYTE* player=*(BYTE**)(gunplayVisibleManager+28);
            BYTE* unit=player?*(BYTE**)(player+172):nullptr;
            gunplayCancerAscentInput((BYTE*)data,unit,elapsed);
        }
        // Capture the final QA-generated native DirectInput key sample beside
        // live movement/combat state while ammunition is exhausted or a pickup
        // is selected. This observes input delivery and actor state only.
        if(gunplayNaturalPve){
            DWORD elapsed=GetTickCount()-gunplayStart;
            BYTE* player=gunplayVisibleManager?*(BYTE**)(gunplayVisibleManager+28):nullptr;
            BYTE* unit=player?*(BYTE**)(player+172):nullptr;
            gunplayUpdateHealthPickupAscent((BYTE*)data,player,unit,elapsed);
            if(unit && (gunplaySeekingAmmo || gunplayNeedsAmmo(unit))){
                static DWORD lastResupplyMovementLog=0;
                if(elapsed-lastResupplyMovementLog>=1000){
                    lastResupplyMovementLog=elapsed;float position[3]={};
                    BYTE* node=*(BYTE**)(unit+4);if(node)gunplayPosition(node,position);
                    BYTE* weapon=gunplayNaturalSlot>=0 && gunplayNaturalSlot<4?*(BYTE**)(unit+144+gunplayNaturalSlot*4):nullptr;
                    int hp=gunplayPlayerAlive(player)?~**(int**)(unit+132):0;
                    float ammoDx=gunplayAmmoPosition[0]-position[0],ammoDz=gunplayAmmoPosition[2]-position[2];
                    fprintf(logfile,"GUNPLAY resupply-input ms=%lu needed=%d seeking=%d targetObject=%p ammoTarget=%.3f,%.3f,%.3f ammoDistanceXZ=%.3f ammoHeightDelta=%.3f targetDistance=%.3f targetId=%lu slot=%d weapon=%d magazine=%d reserve=%d hp=%d playerState=%d bodyState=%d firstPerson=%d aimPitch=%.3f aimYaw=%.3f position=%.3f,%.3f,%.3f forward=%d back=%d left=%d right=%d jump=%d jetpack=%d interact=%d fire=%d reload=%d\n",
                        elapsed,gunplayNeedsAmmo(unit),gunplaySeekingAmmo,(void*)gunplayAmmoObject,gunplayAmmoPosition[0],gunplayAmmoPosition[1],gunplayAmmoPosition[2],sqrtf(ammoDx*ammoDx+ammoDz*ammoDz),gunplayAmmoPosition[1]-position[1],gunplayTargetDistance,gunplayPveTargetId,gunplayNaturalSlot,weapon?(int)*(DWORD*)(weapon+888):-1,weapon?~**(int**)(weapon+924):-1,weapon?~**(int**)(weapon+936):-1,hp,player?*(int*)(player+220):-1,*(int*)(unit+128),player?player[394]:0,player?*(float*)(player+292):0,player?*(float*)(player+296):0,position[0],position[1],position[2],((BYTE*)data)[0x11]!=0,((BYTE*)data)[0x1f]!=0,((BYTE*)data)[0x1e]!=0,((BYTE*)data)[0x20]!=0,((BYTE*)data)[0x39]!=0,((BYTE*)data)[0x12]!=0,((BYTE*)data)[0x14]!=0,((BYTE*)data)[0x02]!=0 || ((BYTE*)data)[0x03]!=0 || ((BYTE*)data)[0x04]!=0 || ((BYTE*)data)[0x05]!=0,((BYTE*)data)[0x13]!=0);
                }
            }
        }
    }
    return S_OK;
}
static char (__thiscall* gunplayOriginalFire)(void*,void*,void*,int);
static char (__thiscall* gunplayOriginalWeaponFire)(void*,void*,void*,void*,int,int,int);
static int (__thiscall* gunplayOriginalBullet)(void*,void*,void*,int);
static void (__thiscall* gunplayOriginalWeaponUpdate)(void*,int,float);
static void __fastcall gunplayWeaponUpdate(BYTE* weapon,void*,int now,float delta) {
    if(*(DWORD*)(weapon+188)!=0){gunplayOriginalWeaponUpdate(weapon,now,delta);return;}
    void* scene=*(void**)(weapon+164);void* attrs=((void* (__thiscall*)(void*))(*(void***)scene)[288/4])(scene);
    int side=((char (__thiscall*)(void*,const char*))(*(void***)attrs)[324/4])(attrs,"IRR_LogicOnly")?1:0;
    DWORD beforeBits=~**(DWORD**)(weapon+1072);float before=0;memcpy(&before,&beforeBits,4);
    gunplayOriginalWeaponUpdate(weapon,now,delta);
    DWORD afterBits=~**(DWORD**)(weapon+1072);float after=0;memcpy(&after,&afterBits,4);
    fprintf(logfile,"GUNPLAY weaponupdate ms=%lu side=%d now=%d delta=%.9f before=%.9f after=%.9f index=%lu\n",GetTickCount()-gunplayStart,side,now,delta,before,after,*(DWORD*)(weapon+888));
}
using GunplayNpcDamage=void (__thiscall*)(void*,void*,unsigned,void*,void*,int,int,int,int,int,int,int,int,int);
static GunplayNpcDamage gunplayOriginalNpcDamage;
static void __fastcall gunplayNpcDamage(BYTE* unit,void*,void* source,unsigned damage,void* hit,void* direction,int kind,int shooter,int target,int percent,int flag1,int flag2,int element,int power,int flag3) {
    BYTE* manager=*(BYTE**)(unit+124);BYTE* wrapper=*(BYTE**)(unit+128);int before=~**(int**)(unit+136);int id=wrapper?*(int*)(wrapper+88):-1;int side=manager==gunplayVisibleManager?0:manager==gunplayAuthorityManager?1:-1;
    DWORD entered=GetTickCount()-gunplayStart;int impactScope=*(int*)(battleSystem+3904);
    // Retail applies the shooter's evolving PvE power before body-part percent.
    // Read it at entry: a kill can level the player up during this very call.
    float damageScale=1.0f;unsigned nativeScaledDamage=damage;
    if(side==0 && shooter>=0 && shooter<50 && element<127){
        BYTE* role=((BYTE* (__thiscall*)(void*,DWORD))(battleCore+0x12dd0))(manager,(DWORD)shooter);
        BYTE* stats=role?*(BYTE**)(role+56):nullptr;
        if(stats){damageScale=*(float*)(stats+92);nativeScaledDamage=(unsigned)(damage*(double)damageScale);}
    }
    BYTE* visiblePlayer=*(BYTE**)(gunplayVisibleManager+28);
    int impactFirstPerson=visiblePlayer?visiblePlayer[394]:-1;
    const char* previousSoundContext=combatSoundContext;int previousSoundLogic=combatSoundLogic;
    combatSoundContext="npc-hit";combatSoundLogic=side;
    gunplayOriginalNpcDamage(unit,source,damage,hit,direction,kind,shooter,target,percent,flag1,flag2,element,power,flag3);
    combatSoundContext=previousSoundContext;combatSoundLogic=previousSoundLogic;
    if(gunplayNaturalPve && localProfile.scene==0 && side==1){
        auto progress=gunplayCombatProgress.observeDamage((DWORD)id,before,~**(int**)(unit+136),shooter,element,entered);
        if(progress!=reborn::pveqa::CombatProgress::Damage::None)fprintf(logfile,"GUNPLAY combatdamage ms=%lu target=%d before=%d after=%d shooter=%d element=%d playerEffective=%d authorityReadOnly=1\n",entered,id,before,~**(int**)(unit+136),shooter,element,progress==reborn::pveqa::CombatProgress::Damage::Player);
    }
    const auto* identity=gunCoverageIdentity(wrapper,manager);
    bool coverageIdentity=identity && !gunCoverageTargetResource.empty() && identity->resource==gunCoverageTargetResource;
    if(coverageIdentity && side==1 && shooter==0 && element!=127 && before>~**(int**)(unit+136)){
        gunCoverageAuthorityAt=entered;gunCoverageAuthorityId=(DWORD)id;
        gunCoverageAuthorityDamage=damage*(unsigned)percent/100;
        gunCoverageTryAccept();
    }
    if(coverageIdentity && side==0 && shooter==0 && element!=127){
        gunCoverageVisibleAt=entered;gunCoverageVisibleId=(DWORD)id;
        gunCoverageVisibleDamage=damage*(unsigned)percent/100;
        gunCoverageTryAccept();
    }
    if(shooter==0 || shooter==60){
        fprintf(logfile,"GUNPLAY npchit ms=%lu done=%lu side=%d id=%d shooter=%d damage=%u percent=%d before=%d after=%d element=%d scope=%d source=%lu firstPerson=%d ai=%d resource=%s wrapper=%lu damageScale=%.9f nativeScaledDamage=%u\n",entered,GetTickCount()-gunplayStart,side,id,shooter,damage,percent,before,~**(int**)(unit+136),element,impactScope,(DWORD)source,impactFirstPerson,identity?identity->ai:-1,identity?identity->resource.c_str():"UNKNOWN",(DWORD)wrapper,damageScale,nativeScaledDamage);
    }
    // QA assistance also accepts native periodic damage when scripted walking stalls.
    if(pveQaAssistanceEnabled && side==1 && before>~**(int**)(unit+136))
        splashPveQaAssistance(manager,(DWORD)id,shooter,[&](BYTE* other,DWORD otherId,unsigned amount){
            gunplayOriginalNpcDamage(other,source,amount,hit,direction,kind,shooter,(int)otherId,percent,flag1,flag2,element,power,flag3);
        });
}
static int (__thiscall* gunplayOriginalDamageNumber)(void*,void*,void*);
static int __fastcall gunplayDamageNumber(BYTE* ui,void*,unsigned* amount,float* position) {
    // 3E870 passes &unsigned damage. 52890 copies these bits with MOV;
    // the decompiler's float pointer inference is not this field's type.
    DWORD elapsed=GetTickCount()-gunplayStart;
    fprintf(logfile,"GUNPLAY feedback ms=%lu damage=%u world=%.3f,%.3f,%.3f\n",elapsed,*amount,position[0],position[1],position[2]);
    if(!gunCoverageTargetResource.empty() && gunCoverageAuthorityAt &&
       (elapsed>gunCoverageAuthorityAt?elapsed-gunCoverageAuthorityAt:gunCoverageAuthorityAt-elapsed)<=20 &&
       *amount==gunCoverageAuthorityDamage){gunCoverageFeedbackAt=elapsed;gunCoverageFeedbackDamage=*amount;gunCoverageTryAccept();}
    return gunplayOriginalDamageNumber(ui,amount,position);
}
static char __fastcall gunplayWeaponFire(BYTE* weapon,void*,void* output,void* recoil,void* origin,int transform,int state,int timestamp) {
    int previous=gunplayActiveLogic;DWORD previousAttempt=gunplayActiveAttempt;gunplayActiveAttempt=++gunplayAttemptSequence;DWORD entered=GetTickCount()-gunplayStart;void* scene=*(void**)(weapon+164);
    void* attrs=((void* (__thiscall*)(void*))(*(void***)scene)[288/4])(scene);
    gunplayActiveLogic=((char (__thiscall*)(void*,const char*))(*(void***)attrs)[324/4])(attrs,"IRR_LogicOnly")?1:0;
    DWORD cooldownBits=~**(DWORD**)(weapon+1072),reloadBits=~**(DWORD**)(weapon+1068);float cooldown=0,reload=0;memcpy(&cooldown,&cooldownBits,4);memcpy(&reload,&reloadBits,4);
    int ammo=~**(int**)(weapon+924),pool=~**(int**)(weapon+1108),capacity=*(int*)(weapon+356);
    BYTE* poolItems=*(BYTE**)(weapon+348);bool poolReady=poolItems && pool>=0 && pool<capacity && *(DWORD*)(poolItems+20*pool+16)!=0;
    reborn::solo::spread.begin(weapon,(float*)origin,timestamp);
    const char* previousSoundContext=combatSoundContext;int previousSoundWeapon=combatSoundWeapon,previousSoundLogic=combatSoundLogic;
    combatSoundContext="weapon";combatSoundWeapon=(int)*(DWORD*)(weapon+888);combatSoundLogic=gunplayActiveLogic;
    char result=gunplayOriginalWeaponFire(weapon,output,recoil,origin,transform,state,timestamp);
    combatSoundContext=previousSoundContext;combatSoundWeapon=previousSoundWeapon;combatSoundLogic=previousSoundLogic;
    reborn::solo::spread.finish(result!=0);
    if(*(DWORD*)(weapon+188)==0)fprintf(logfile,"GUNPLAY weaponattempt ms=%lu done=%lu phase=%d logicOnly=%d timestamp=%d result=%d cooldown=%.9f reload=%.9f ammo=%d ammoAfter=%d pool=%d capacity=%d poolReady=%d attempt=%lu command=%lu\n",entered,GetTickCount()-gunplayStart,gunplayStage,gunplayActiveLogic,timestamp,result?1:0,cooldown,reload,ammo,~**(int**)(weapon+924),pool,capacity,poolReady,gunplayActiveAttempt,gunplayActiveCommand);
    if(result && *(DWORD*)(weapon+188)==0){
        BYTE* manager=gunplayActiveLogic?gunplayAuthorityManager:gunplayVisibleManager;
        BYTE* player=manager?*(BYTE**)(manager+28):nullptr;
        BYTE* unit=player?*(BYTE**)(player+172):nullptr;int slot=-1;
        if(unit)for(int i=0;i<4;++i)if(*(BYTE**)(unit+144+4*i)==weapon){slot=i;break;}
        ++gunplayShots;fprintf(logfile,"GUNPLAY weaponfire ms=%lu phase=%d index=%lu logicOnly=%d shot=%lu slot=%d firstPerson=%d\n",GetTickCount()-gunplayStart,gunplayStage,*(DWORD*)(weapon+888),gunplayActiveLogic,gunplayShots,slot,player?player[394]:-1);
    }
    gunplayActiveLogic=previous;gunplayActiveAttempt=previousAttempt;return result;
}
static char __fastcall gunplayFire(BYTE* player,void*,float* origin,float* angles,int now) {
    DWORD entered=GetTickCount()-gunplayStart;float cooldown=*(float*)(player+308);BYTE* unit=*(BYTE**)(player+172);
    int side=player==*(BYTE**)(gunplayVisibleManager+28)?0:gunplayAuthorityManager && player==*(BYTE**)(gunplayAuthorityManager+28)?1:-1;
    int playerState=*(int*)(player+220),unitState=unit?*(int*)(unit+292):-1,bodyState=unit?*(int*)(unit+128):-1;
    if(gunplayScopeTrack && side>=0)fprintf(logfile,"GUNPLAY firepose ms=%lu side=%d scope=%d origin=%.6f,%.6f,%.6f angles=%.6f,%.6f,%.6f aim=%.6f,%.6f,%.6f\n",
        entered,side,*(int*)(battleSystem+3904),origin[0],origin[1],origin[2],angles[0],angles[1],angles[2],*(float*)(player+292),*(float*)(player+296),*(float*)(player+300));
    char result=gunplayOriginalFire(player,origin,angles,now);
    if(side>=0)fprintf(logfile,"GUNPLAY playerattempt ms=%lu done=%lu side=%d result=%d cooldown=%.9f playerState=%d unitState=%d bodyState=%d timestamp=%d command=%lu\n",entered,GetTickCount()-gunplayStart,side,result?1:0,cooldown,playerState,unitState,bodyState,now,gunplayActiveCommand);
    if(player==*(BYTE**)(*(BYTE**)(battleSystem+3712)+28) && result) {
        ++gunplayShots;
        fprintf(logfile,"GUNPLAY fire ms=%lu phase=%d shot=%lu now=%d origin=%.6f,%.6f,%.6f angles=%.6f,%.6f,%.6f\n",GetTickCount()-gunplayStart,gunplayStage,gunplayShots,now,origin[0],origin[1],origin[2],angles[0],angles[1],angles[2]);
    }
    return result;
}
static void gunplayLogScopedRay(const float* origin,const float* direction,int timestamp) {
    if(!gunplayPveScope || !gunplayPveTargetWrapper)return;
    BYTE* targetUnit=*(BYTE**)(gunplayPveTargetWrapper+20);
    BYTE* targetNode=targetUnit?*(BYTE**)(targetUnit+4):nullptr;
    if(!targetNode)return;
    float target[3]={};gunplayPosition(targetNode,target);
    float aimPoint[3]={};if(!gunplayTargetAimPoint(targetUnit,aimPoint))return;
    float dx=aimPoint[0]-origin[0],dy=aimPoint[1]-origin[1],dz=aimPoint[2]-origin[2];
    float targetLength=sqrtf(dx*dx+dy*dy+dz*dz);
    float directionLength=sqrtf(direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2]);
    float aimError=-1.0f;
    if(targetLength>0.0001f && directionLength>0.0001f){
        float cosine=(dx*direction[0]+dy*direction[1]+dz*direction[2])/(targetLength*directionLength);
        if(cosine>1.0f)cosine=1.0f;else if(cosine<-1.0f)cosine=-1.0f;
        aimError=acosf(cosine)*57.2957795f;
    }
    fprintf(logfile,"GUNPLAY scopedray ms=%lu timestamp=%d target=%lu scope=%d origin=%.5f,%.5f,%.5f targetPos=%.5f,%.5f,%.5f aimPoint=%.5f,%.5f,%.5f direction=%.6f,%.6f,%.6f range=%.4f aimErrorDeg=%.4f\n",
        GetTickCount()-gunplayStart,timestamp,*(DWORD*)(gunplayPveTargetWrapper+88),*(int*)(battleSystem+3904),origin[0],origin[1],origin[2],target[0],target[1],target[2],aimPoint[0],aimPoint[1],aimPoint[2],direction[0],direction[1],direction[2],targetLength,aimError);
    if(gunplayNativeTargetCenter){const float* center=(const float*)(targetNode+184);const float* extent=(const float*)(targetNode+196);
        fprintf(logfile,"GUNPLAY targetbounds ms=%lu target=%lu center=%.5f,%.5f,%.5f extent=%.5f,%.5f,%.5f worldCenter=%.5f,%.5f,%.5f meshLoaded=%d readOnly=1\n",GetTickCount()-gunplayStart,*(DWORD*)(gunplayPveTargetWrapper+88),center[0],center[1],center[2],extent[0],extent[1],extent[2],aimPoint[0],aimPoint[1],aimPoint[2],*(void**)(targetNode+252)!=nullptr);}
}
static int __fastcall gunplayBullet(BYTE* projectile,void*,float* origin,float* direction,int timestamp) {
    reborn::solo::spread.projectile(projectile,origin,direction,timestamp);
    if(*(DWORD*)(projectile+188)==0) {
        ++gunplayBullets;
        BYTE* player=*(BYTE**)(gunplayVisibleManager+28);
        if(gunplayNativeMuzzleOrigin && gunplayActiveLogic==0 && player){
            BYTE* unit=*(BYTE**)(player+172);BYTE* node=unit?*(BYTE**)(unit+4):nullptr;
            if(node){
                float actor[3]={};gunplayPosition(node,actor);
                float dx=origin[0]-actor[0],dy=origin[1]-actor[1],dz=origin[2]-actor[2];
                if(std::isfinite(dx) && std::isfinite(dy) && std::isfinite(dz) &&
                   dx*dx+dz*dz<16.f && dy>=0.f && dy<=2.5f){
                    // Observe the native muzzle; only the next QA mouse sample uses it.
                    float heading=*(float*)(player+296)*.01745329252f;
                    gunplayMuzzleLocalOffset[0]=dx*cosf(heading)-dz*sinf(heading);
                    gunplayMuzzleLocalOffset[1]=dy;
                    gunplayMuzzleLocalOffset[2]=dx*sinf(heading)+dz*cosf(heading);
                    gunplayMuzzleObserved=true;
                    fprintf(logfile,"GUNPLAY muzzleinput ms=%lu local=%.6f,%.6f,%.6f readOnly=1\n",GetTickCount()-gunplayStart,gunplayMuzzleLocalOffset[0],dy,gunplayMuzzleLocalOffset[2]);
                }
            }
        }
        fprintf(logfile,"GUNPLAY projectile ms=%lu phase=%d bullet=%lu origin=%.6f,%.6f,%.6f direction=%.6f,%.6f,%.6f timestamp=%d logicOnly=%d attempt=%lu command=%lu scope=%d object=%lu firstPerson=%d\n",GetTickCount()-gunplayStart,gunplayStage,gunplayBullets,origin[0],origin[1],origin[2],direction[0],direction[1],direction[2],timestamp,gunplayActiveLogic,gunplayActiveAttempt,gunplayActiveCommand,*(int*)(battleSystem+3904),(DWORD)projectile,player?player[394]:-1);
        gunplayLogScopedRay(origin,direction,timestamp);
        if(gunplayBullets==1)fprintf(logfile,"GUNPLAY projectile caller rva=%08lX\n",(DWORD)((BYTE*)_ReturnAddress()-battleCore));
    }
    return gunplayOriginalBullet(projectile,origin,direction,timestamp);
}
static void* gunplayDetour(DWORD offset,void* replacement,const BYTE* expected,int size) {
    BYTE* target=battleCore+offset;if(memcmp(target,expected,size))return nullptr;
    BYTE* stub=(BYTE*)VirtualAlloc(nullptr,size+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);if(!stub)return nullptr;
    memcpy(stub,target,size);stub[size]=0xe9;*(DWORD*)(stub+size+1)=(DWORD)((target+size)-(stub+size+5));
    redirectBattleCall(target,replacement);return stub;
}
static void gunplayInstallSamples() {
    char spread[8]={};bool spreadEnabled=localProfile.mode==6 && GetEnvironmentVariableA("REBORN_GUNPLAY_MATCH_SPREAD",spread,sizeof(spread));
    reborn::solo::spread.enable(spreadEnabled);
    reborn::solo::spread.observer=[](const reborn::solo::Spread::Event& e){
        fprintf(logfile,"GUNPLAY spread ms=%lu side=%d enabled=%d matched=%d applied=%d index=%lu pellet=%lu count=%lu original=%.6f,%.6f,%.6f direction=%.6f,%.6f,%.6f attempt=%lu command=%lu\n",GetTickCount()-gunplayStart,e.authority,e.enabled,e.matched,e.applied,e.index,e.pellet,e.count,e.original[0],e.original[1],e.original[2],e.direction[0],e.direction[1],e.direction[2],gunplayActiveAttempt,gunplayActiveCommand);
    };
    if(qaCaptureDevice){gunplayRenderDeviceTable=*(void***)qaCaptureDevice;gunplayOriginalTransform=(decltype(gunplayOriginalTransform))gunplayRenderDeviceTable[44];DWORD old=0;VirtualProtect(gunplayRenderDeviceTable+44,sizeof(void*),PAGE_READWRITE,&old);gunplayRenderDeviceTable[44]=(void*)gunplayTransform;VirtualProtect(gunplayRenderDeviceTable+44,sizeof(void*),old,&old);}
    BYTE* input=*(BYTE**)(battleSystem+28);
    for(int i=0;i<2;++i) {
        BYTE* object=*(BYTE**)(input+(i?64:68));BYTE* device=object?*(BYTE**)(object+(i?32:60)):nullptr;
        if(!device)continue;
        void** table=*(void***)device;
        void** clone=(void**)VirtualAlloc(nullptr,32*sizeof(void*),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        memcpy(clone,table,32*sizeof(void*));clone[9]=(void*)gunplayDeviceState;*(void***)device=clone;
        if(i){gunplayKeyboardDevice=device;gunplayKeyboardOriginalTable=table;gunplayKeyboardTable=clone;}
        else{gunplayMouseDevice=device;gunplayMouseOriginalTable=table;gunplayMouseTable=clone;}
    }
    const BYTE fireBytes[]={0x83,0xec,0x18,0x57,0x8b,0xf9};
    const BYTE bulletBytes[]={0x8b,0x44,0x24,0x08,0x56,0x8b,0xf1};
    const BYTE weaponFireBytes[]={0x55,0x8b,0xec,0x83,0xe4,0xf8};
    BYTE npcBytes[]={0x6a,0xff,0x68,0,0,0,0};*(DWORD*)(npcBytes+3)=(DWORD)(battleCore+0x105d38);
    BYTE authorityBytes[]={0x6a,0xff,0x68,0,0,0,0};*(DWORD*)(authorityBytes+3)=(DWORD)(battleCore+0x114c3b);
    const BYTE feedbackBytes[]={0x8b,0x89,0x90,0x00,0x00,0x00};
    gunplayOriginalFire=(decltype(gunplayOriginalFire))gunplayDetour(0x22750,(void*)gunplayFire,fireBytes,sizeof(fireBytes));
    gunplayOriginalBullet=(decltype(gunplayOriginalBullet))gunplayDetour(0x612a0,(void*)gunplayBullet,bulletBytes,sizeof(bulletBytes));
    gunplayOriginalWeaponFire=(decltype(gunplayOriginalWeaponFire))gunplayDetour(0x978a0,(void*)gunplayWeaponFire,weaponFireBytes,sizeof(weaponFireBytes));
    gunplayOriginalWeaponUpdate=(decltype(gunplayOriginalWeaponUpdate))gunplayDetour(0x9ab30,(void*)gunplayWeaponUpdate,weaponFireBytes,sizeof(weaponFireBytes));
    gunplayOriginalAuthorityCommand=(decltype(gunplayOriginalAuthorityCommand))gunplayDetour(0xb70f0,(void*)gunplayAuthorityCommand,authorityBytes,sizeof(authorityBytes));
    gunplayOriginalNpcDamage=(GunplayNpcDamage)gunplayDetour(0x3e870,(void*)gunplayNpcDamage,npcBytes,sizeof(npcBytes));
    gunplayOriginalDamageNumber=(decltype(gunplayOriginalDamageNumber))gunplayDetour(0xc1020,(void*)gunplayDamageNumber,feedbackBytes,sizeof(feedbackBytes));
    if(GetEnvironmentVariableA("REBORN_QA_COMBAT_FEEDBACK",nullptr,0)){
        const BYTE hurtBytes[]={0x83,0xec,0x10,0x56,0x8b,0xf1};
        const BYTE towerBytes[]={0x83,0xec,0x0c,0x56,0x8b,0xf1};
        BYTE playerBytes[]={0x6a,0xff,0x68,0,0,0,0};*(DWORD*)(playerBytes+3)=(DWORD)(battleCore+0x104ddb);
        BYTE directionBytes[]={0x8b,0x44,0x24,0x04,0xd9,0x05,0,0,0,0};
        *(DWORD*)(directionBytes+6)=(DWORD)(battleCore+0x13e0b0);
        combatOriginalHurt=(decltype(combatOriginalHurt))gunplayDetour(0x58c90,(void*)combatPlayerHurt,hurtBytes,sizeof(hurtBytes));
        combatOriginalTowerDamage=(decltype(combatOriginalTowerDamage))gunplayDetour(0x8cd50,(void*)combatTowerDamage,towerBytes,sizeof(towerBytes));
        combatOriginalDirection=(decltype(combatOriginalDirection))gunplayDetour(0x589d0,(void*)combatPlayerDirection,directionBytes,sizeof(directionBytes));
        combatOriginalPlayerDamage=(decltype(combatOriginalPlayerDamage))gunplayDetour(0x32d20,(void*)combatPlayerDamage,playerBytes,sizeof(playerBytes));
        fprintf(logfile,"COMBATQA hooks blood=%d tower=%d direction=%d player=%d\n",combatOriginalHurt!=nullptr,combatOriginalTowerDamage!=nullptr,combatOriginalDirection!=nullptr,combatOriginalPlayerDamage!=nullptr);
    }
    fprintf(logfile,"GUNPLAY hooks mouse=%d fire=%d bullet=%d weapon=%d update=%d authority=%d npc=%d feedback=%d\n",gunplayMouseTable!=nullptr,gunplayOriginalFire!=nullptr,gunplayOriginalBullet!=nullptr,gunplayOriginalWeaponFire!=nullptr,gunplayOriginalWeaponUpdate!=nullptr,gunplayOriginalAuthorityCommand!=nullptr,gunplayOriginalNpcDamage!=nullptr,gunplayOriginalDamageNumber!=nullptr);fflush(logfile);
    gunplayStart=GetTickCount();
    combatSoundObserve();
    gunplayLogicObject=*(BYTE**)(battleSystem+3148);
    if(gunplayLogicObject && gunplayAuthorityManager){gunplayLogicOriginalTable=*(void***)gunplayLogicObject;
        gunplayOriginalLogicTick=(decltype(gunplayOriginalLogicTick))gunplayLogicOriginalTable[0];
        gunplayLogicTable=(void**)VirtualAlloc(nullptr,8*sizeof(void*),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(gunplayLogicTable){memcpy(gunplayLogicTable,gunplayLogicOriginalTable,8*sizeof(void*));gunplayLogicTable[0]=(void*)gunplayLogicTick;*(void***)gunplayLogicObject=gunplayLogicTable;}
        fprintf(logfile,"GUNPLAY logic method rva=%08lX\n",(DWORD)((BYTE*)gunplayOriginalLogicTick-battleCore));
        char align[8]={};gunplayAlignLocalTicks=localProfile.mode==6 && GetEnvironmentVariableA("REBORN_GUNPLAY_ALIGN_LOCAL_TICKS",align,sizeof(align));
        if(gunplayAlignLocalTicks){
            if(reborn::solo::tickOrder.install(battleCore,gunplayLogicObject)){
                fprintf(logfile,"GUNPLAY shared input-before-local-logic enabled; original delta and native weapon rules retained\n");
            }else{gunplayAlignLocalTicks=false;fprintf(logfile,"GUNPLAY experimental tick call verification failed\n");}
        }
    }
}
// Disposable offscreen process only. Initial inventory of the genuine input
// adapter and native loop; this mode never receives physical mouse commands.
static bool gunplayQaInventory(BYTE* gm,BYTE* authority) {
    static bool printed=false;static DWORD lastSample;
    if(!printed) {
        printed=true;qaVirtualCursor=true;gunplayVisibleManager=gm;gunplayAuthorityManager=authority;
        char pveTarget[8]={};gunplayPveTarget=localProfile.mode==6 && GetEnvironmentVariableA("REBORN_GUNPLAY_PVE_TARGET",pveTarget,sizeof(pveTarget));
        char pveScope[8]={};gunplayPveScope=gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_PVE_SCOPE",pveScope,sizeof(pveScope));
        gunplayFirstPerson=gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_FIRST_PERSON",nullptr,0)!=0;
        char fireSlot[8]={};int requestedSlot=0;
        if(gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_FIRE_SLOT",fireSlot,sizeof(fireSlot)) &&
           sscanf_s(fireSlot,"%d",&requestedSlot)==1 && requestedSlot>=0 && requestedSlot<=1)gunplayFixtureSlot=requestedSlot;
        fprintf(logfile,"GUNPLAY fixture input fireSlot=%d firstPerson=%d\n",gunplayFixtureSlot,gunplayFirstPerson);
        char targetResource[256]={};
        if(gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_TARGET_AI_RESOURCE",targetResource,sizeof(targetResource)) && targetResource[0]){
            for(char* p=targetResource;*p;++p)if(*p>='A' && *p<='Z')*p=(char)(*p-'A'+'a');
            for(char* p=targetResource;*p;++p)if(*p=='\\')*p='/';
            gunCoverageTargetResource=targetResource;
            fprintf(logfile,"GUNCOV targetresource requested=%s exact=1\n",gunCoverageTargetResource.c_str());
        }
        char targetLimit[32]={};unsigned requestedTargetLimit=0;
        if(gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_TARGET_LIMIT_MS",targetLimit,sizeof(targetLimit)) &&
           sscanf_s(targetLimit,"%u",&requestedTargetLimit)==1 && requestedTargetLimit>=28000 && requestedTargetLimit<=3600000)
            gunplayTargetLimit=requestedTargetLimit;
        if(gunplayPveTarget)fprintf(logfile,"GUNCOV targetlimit ms=%lu fixture=qa_wait_only\n",gunplayTargetLimit);
        gunplayScopeTrack=gunplayPveScope && GetEnvironmentVariableA("REBORN_GUNPLAY_SCOPE_TRACK",nullptr,0)!=0;
        gunplayNativeTargetCenter=gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_NATIVE_TARGET_CENTER",nullptr,0)!=0;
        gunplayNativeMuzzleOrigin=gunplayScopeTrack && gunplayNativeTargetCenter &&
            GetEnvironmentVariableA("REBORN_GUNPLAY_NATIVE_MUZZLE_ORIGIN",nullptr,0)!=0;
        char scopeTolerance[32]={};float requestedTolerance=0;
        if(gunplayScopeTrack && GetEnvironmentVariableA("REBORN_GUNPLAY_SCOPE_AIM_TOLERANCE",scopeTolerance,sizeof(scopeTolerance)) &&
           sscanf_s(scopeTolerance,"%f",&requestedTolerance)==1 && requestedTolerance>=.1f && requestedTolerance<=15.f)
            gunplayScopeAimTolerance=requestedTolerance;
        char aimHeight[32]={};float requestedHeight=0;
        if(gunplayScopeTrack && GetEnvironmentVariableA("REBORN_GUNPLAY_SCOPE_AIM_ORIGIN_HEIGHT",aimHeight,sizeof(aimHeight)) &&
           sscanf_s(aimHeight,"%f",&requestedHeight)==1 && requestedHeight>=0.f && requestedHeight<=2.5f)
            gunplayScopeAimOriginHeight=requestedHeight;
        fprintf(logfile,"GUNPLAY evidence version=2 directScope=1 scopeTrack=%d\n",gunplayScopeTrack);
        if(gunplayScopeTrack)fprintf(logfile,"GUNPLAY scopeAimTolerance degrees=%.3f inputOnly=1\n",gunplayScopeAimTolerance);
        if(gunplayScopeTrack)fprintf(logfile,"GUNPLAY scopeAimOriginHeight metres=%.3f inputOnly=1\n",gunplayScopeAimOriginHeight);
        char singleApproach[8]={};gunplaySingleApproach=gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_SINGLE_APPROACH",singleApproach,sizeof(singleApproach));
        char jitter[8]={};gunplayJitter=GetEnvironmentVariableA("REBORN_GUNPLAY_JITTER",jitter,sizeof(jitter))!=0;
        char natural[32]={};gunplayNaturalPve=gunplayPveTarget && GetEnvironmentVariableA("REBORN_GUNPLAY_NATURAL_PVE",natural,sizeof(natural));
        gunplayNaturalResupplyWeapon=gunplayNaturalPve &&
            GetEnvironmentVariableA("REBORN_GUNPLAY_RESUPPLY_WEAPON",nullptr,0)!=0;
        if(gunplayNaturalPve)fprintf(logfile,"GUNPLAY resupplyweapon enabled=%d inputOnly=1 inventoryWrites=0\n",gunplayNaturalResupplyWeapon);
        wchar_t navigationPath[32768]={};char navigationHash[65]={};DWORD navigationHashLength=
            GetEnvironmentVariableA("REBORN_GUNPLAY_NAVIGATION_SHA256",navigationHash,sizeof(navigationHash));
        if(gunplayNaturalPve && (localProfile.scene==0 || localProfile.scene==1) &&
           GetEnvironmentVariableW(L"REBORN_GUNPLAY_NAVIGATION",navigationPath,_countof(navigationPath))){
            FILE* stream=nullptr;bool loaded=false;
            if(!_wfopen_s(&stream,navigationPath,L"rb") && stream){
                const char* expectedHash=navigationHashLength==64?navigationHash:
                    (localProfile.scene==1?"9A5344B95466420A753ED61D63511999CE2059D2981965C715CE9D094623F974":
                    "89E4184FEFB345BAC2E88112377E52E6D87357E1512B40312B7BE72AAA08BA7F");
                loaded=reborn::cooperativeqa::readNavigationGraph(stream,gunplayNaturalNavigation,expectedHash);fclose(stream);
            }
            fprintf(logfile,"GUNPLAY walkinggraph loaded=%d nodes=%u edges=%u inputOnly=1\n",loaded,
                (unsigned)gunplayNaturalNavigation.nodes.size(),(unsigned)gunplayNaturalNavigation.edges.size());
        }
        if(gunplayNaturalPve){unsigned seconds=0;if(sscanf_s(natural,"%u",&seconds)==1 && seconds>=30 && seconds<=3600)gunplayNaturalLimit=seconds*1000;
            fprintf(logfile,"GUNPLAY natural policy limitMs=%lu input-only=%d position-fixture=0 hp-writes=%d clock-fixture=0 explicit-outcome=0\n",
                gunplayNaturalLimit,!pveQaAssistanceEnabled,pveQaAssistanceEnabled);}
        if(gunplayNaturalPve)fprintf(logfile,"GUNPLAY targetpolicy policy=%s%s inputOnly=1\n",
            localProfile.scene==1?"tower-threat-nearest-fallback":"nearest",
            localProfile.scene==1?" towerRadius=12 playerRange=36 sameLayerMetres=3":"");
        char distance[32]={};float requestedDistance=0;
        if(GetEnvironmentVariableA("REBORN_GUNPLAY_APPROACH_DISTANCE",distance,sizeof(distance)) && sscanf_s(distance,"%f",&requestedDistance)==1 && requestedDistance>=1.5f && requestedDistance<=30)gunplayApproachDistance=requestedDistance;
        gunplaySupportedEncounter=gunplayPveTarget && !gunplayNaturalPve &&
            GetEnvironmentVariableA("REBORN_GUNPLAY_SUPPORTED_ENCOUNTER",nullptr,0)!=0;
        if(gunplaySupportedEncounter)gunplayLoadEncounterGeometry();
        fprintf(logfile,"GUNPLAY fixture policy singleApproach=%d boundedJitter=%d\n",gunplaySingleApproach,gunplayJitter);
        if(localProfile.mode==0){float anchor[3]={};BYTE* player=*(BYTE**)(gm+28);BYTE* node=*(BYTE**)(*(BYTE**)(player+172)+4);float scratch[3]={};float* current=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);memcpy(anchor,current,sizeof(anchor));
            for(BYTE* manager:{gm,authority})if(manager)for(int seat=0;seat<2;++seat)if(BYTE* target=*(BYTE**)(manager+28+seat*4)){float position[3]={anchor[0],anchor[1],anchor[2]+(seat?6.0f:0)};((int (__thiscall*)(void*,void*,int))(battleCore+0x264e0))(target,position,0);}fprintf(logfile,"GUNPLAY fixture target native-position setup both managers anchor=%.3f,%.3f,%.3f target 6m ahead; no HP, aim or damage writes\n",anchor[0],anchor[1],anchor[2]);}
        RECT client={};GetClientRect(*(HWND*)(battleSystem+204),&client);POINT center={client.right/2,client.bottom/2};ClientToScreen(*(HWND*)(battleSystem+204),&center);qaVirtualPoint=center;
        fprintf(logfile,"GUNPLAY inventory system=%p normal=%.6f zoom=%.6f mouseScale=%.6f scope=%d trajectory=%d fpsLimit=%d throttle=%d visibleRetail=%d authorityRetail=%d\n",battleSystem,*(float*)(battleSystem+5036),*(float*)(battleSystem+5040),*(float*)(battleSystem+4932),*(int*)(battleSystem+3904),battleSystem[3416],*(int*)(battleSystem+128),battleSystem[135],gm[599],authority?authority[599]:0);
        for(int offset:{0,28}) {
            BYTE* object=offset?*(BYTE**)(battleSystem+offset):battleSystem;
            if(!object)continue;void** table=*(void***)object;
            fprintf(logfile,"GUNPLAY object offset=%d pointer=%p table=%p bytes=",offset,object,table);
            for(int i=0;i<96;++i)fprintf(logfile,"%02x",object[i]);fprintf(logfile,"\n");
            for(int i=0;i<18;++i){HMODULE owner=nullptr;char path[MAX_PATH]={};GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)table[i],&owner);if(owner)GetModuleFileNameA(owner,path,MAX_PATH);fprintf(logfile,"GUNPLAY vtable offset=%d slot=%d address=%p rva=%08lX module=%s\n",offset,i,table[i],(DWORD)((BYTE*)table[i]-(BYTE*)owner),path);}
            if(offset)for(int slot:{4,5}) {
                BYTE* state=((BYTE* (__thiscall*)(void*))table[slot])(object);
                fprintf(logfile,"GUNPLAY input state slot=%d pointer=%p bytes=",slot,state);
                if(state)for(int i=0;i<96;++i)fprintf(logfile,"%02x",state[i]);fprintf(logfile,"\n");
            }
        }
        BYTE* player=*(BYTE**)(gm+28);BYTE* unit=player?*(BYTE**)(player+172):nullptr;
        if(unit)for(int slot=0;slot<4;++slot)if(BYTE* weapon=*(BYTE**)(unit+144+slot*4)) {fprintf(logfile,"GUNPLAY weapon slot=%d index=%lu fields=",slot,*(DWORD*)(weapon+888));for(int i=888;i<1060;i+=4)fprintf(logfile,"%08lx,",*(DWORD*)(weapon+i));fprintf(logfile,"\n");}
        if(qaCaptureDevice){IDirect3DSwapChain9* chain=nullptr;D3DPRESENT_PARAMETERS params={};if(SUCCEEDED(qaCaptureDevice->GetSwapChain(0,&chain))){chain->GetPresentParameters(&params);chain->Release();}fprintf(logfile,"GUNPLAY display width=%u height=%u interval=%08lx windowed=%d\n",params.BackBufferWidth,params.BackBufferHeight,params.PresentationInterval,params.Windowed);}
        fflush(logfile);
        gunplayInstallSamples();
        gunplayCameraCycle=gunplayNaturalPve && GetEnvironmentVariableA("REBORN_GUNPLAY_CAMERA_CYCLE",nullptr,0)!=0;
        gunplayCancerLowerRoundtrip=gunplayNaturalPve && GetEnvironmentVariableA("REBORN_GUNPLAY_CANCER_LOWER",nullptr,0)!=0;
        gunplayDisableCancerWalk=GetEnvironmentVariableA("REBORN_GUNPLAY_DISABLE_CANCER_WALK",nullptr,0)!=0;
        if(gunplayCancerLowerRoundtrip)fprintf(logfile,"GUNPLAY cancerpolicy lowerRoundtrip=1 recovery=%d inputOnly=1\n",!gunplayDisableCancerWalk);
        char route[16]={};int palace=-1;
        if(gunplayNaturalPve && GetEnvironmentVariableA("REBORN_GUNPLAY_ROUTE_PALACE",route,sizeof(route)) && sscanf_s(route,"%d",&palace)==1 && palace>=0 && palace<12 && localProfile.scene==1){gunplayRoutePalace=palace;fprintf(logfile,"GUNPLAY routepolicy palace=%d inputOnly=1\n",palace);}
    }
    DWORD elapsed=GetTickCount()-gunplayStart;
    if(reborn::SoundLoadingFix::qaPlaybackObserver)combatSoundPoll();
    if(combatHurtAt && !combatHurtCaptured && GetTickCount()-combatHurtAt>=80){
        combatHurtCaptured=true;bool captured=gunplayCapture(91);
        fprintf(logfile,"COMBATQA hurt_capture captured=%d phase=91\n",captured);fflush(logfile);
    }
    static DWORD towerFixtureAt=0;static bool towerFixtureCaptured=false;
    if(combatOriginalTowerDamage && !towerFixtureAt && elapsed>=8500 &&
       GetEnvironmentVariableA("REBORN_QA_TOWER_FEEDBACK_FIXTURE",nullptr,0)){
        towerFixtureAt=GetTickCount();
        for(BYTE* manager:{authority,gm}){
            BYTE* pve=manager?*(BYTE**)(manager+24):nullptr;
            BYTE** towers=pve?*(BYTE***)(pve+92):nullptr;int count=pve?*(int*)(pve+100):0;
            for(int i=0;towers && i<count;++i){
                BYTE* tower=towers[i]?*(BYTE**)(towers[i]+20):nullptr;if(!tower)continue;
                const int maximum=*(int*)(tower+0x20c);
                fprintf(logfile,"COMBATQA tower_fixture side=%d index=%d nativeDamage=1 damage=%.1f maximum=%d naturalAttack=0\n",manager==gm?0:1,i,maximum*.8f,maximum);
                combatTowerDamage(tower,nullptr,maximum*.8f);
            }
        }
    }
    if(towerFixtureAt && !towerFixtureCaptured && GetTickCount()-towerFixtureAt>=160){
        towerFixtureCaptured=true;bool captured=gunplayCapture(92);
        fprintf(logfile,"COMBATQA tower_capture captured=%d phase=92\n",captured);fflush(logfile);
    }
    static bool captureAttempted=false;
    if(!captureAttempted){char selected[16]={};int selectedPhase=-1;
        if(GetEnvironmentVariableA("REBORN_GUNPLAY_CAPTURE_PHASE",selected,sizeof(selected)) && sscanf_s(selected,"%d",&selectedPhase)==1 && gunplayStage==selectedPhase){
            captureAttempted=true;fprintf(logfile,"GUNPLAY capture begin phase=%d ms=%lu\n",selectedPhase,elapsed);fflush(logfile);
            bool captured=gunplayCapture(selectedPhase);fprintf(logfile,"GUNPLAY capture complete phase=%d captured=%d ms=%lu\n",selectedPhase,captured,GetTickCount()-gunplayStart);fflush(logfile);
        }
    }
    if(gunplayPveTarget){BYTE* pve=*(BYTE**)(gm+24);BYTE** monsters=pve?*(BYTE***)(pve+72):nullptr;int count=pve?*(int*)(pve+80):0;
        gunplayPveTargetWrapper=nullptr;
        bool naturalSkipActive=false;DWORD naturalSkipTarget=reborn::pveqa::CombatProgress::invalidTarget;BYTE* skippedFallback=nullptr;
        if(gunplayNaturalPve){
            gunplayFindAmmo(gm,elapsed);
            BYTE* player=*(BYTE**)(gm+28);BYTE* body=player?*(BYTE**)(player+172):nullptr;float origin[3]={};if(body)gunplayPosition(*(BYTE**)(body+4),origin);
            gunplayTargetTowerThreat=false;
            naturalSkipActive=gunplayCombatProgress.skipActive(elapsed);
            if(naturalSkipActive)naturalSkipTarget=gunplayCombatProgress.skipTarget;
            gunplayPveTargetId=reborn::pveqa::CombatProgress::invalidTarget;
            bool retainedTarget=false;
            DWORD lockedTarget=(localProfile.scene==0 && gunplayCombatProgress.initialized &&
                gunplayCombatProgress.active)
                ? (DWORD)gunplayCombatProgress.target : reborn::pveqa::CombatProgress::invalidTarget;
            if(lockedTarget!=reborn::pveqa::CombatProgress::invalidTarget)
                for(int i=0;monsters && i<count;++i){BYTE* wrapper=monsters[i];BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;if(!unit || (~**(int**)(unit+136))<=0)continue;
                    DWORD id=*(DWORD*)(wrapper+88);if(gunplayCombatProgress.holdsTarget(id,~**(int**)(unit+136)) && id==lockedTarget && (!naturalSkipActive || id!=naturalSkipTarget)){gunplayPveTargetId=id;retainedTarget=true;break;}}
            if(!retainedTarget && localProfile.scene==1)
                gunplayTargetTowerThreat=gunplaySelectTowerThreat(gm,origin,gunplayPveTargetId);
            if(gunplayTargetTowerThreat)retainedTarget=true;
            if(!retainedTarget){
                float nearest=1e30f;int originPalace=gunplayPalace(gm,origin);
                for(int i=0;body && monsters && i<count;++i){BYTE* wrapper=monsters[i];BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;if(!unit || (~**(int**)(unit+136))<=0)continue;
                    DWORD id=*(DWORD*)(wrapper+88);if(naturalSkipActive && id==naturalSkipTarget)continue;
                    float target[3]={};gunplayPosition(*(BYTE**)(unit+4),target);float dx=target[0]-origin[0],dz=target[2]-origin[2];float distance=dx*dx+dz*dz;
                    distance+=reborn::cooperativeqa::combatTargetLayerPriorityPenalty(
                        {origin[0],origin[1],origin[2]},{target[0],target[1],target[2]});
                    if(localProfile.scene==1 && originPalace!=gunplayPalace(gm,target))distance+=1000000.0f;
                    if(distance<nearest){nearest=distance;gunplayPveTargetId=id;}
                }
            }
        }
        for(int i=0;monsters && i<count;++i){BYTE* wrapper=monsters[i];BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;if(!unit || (~**(int**)(unit+136))<=0)continue;
            DWORD id=*(DWORD*)(wrapper+88);
            if(gunplayNaturalPve && naturalSkipActive && id==naturalSkipTarget){if(!skippedFallback)skippedFallback=wrapper;continue;}
            if(gunplayPveTargetId!=reborn::pveqa::CombatProgress::invalidTarget && id!=gunplayPveTargetId)continue;gunplayPveTargetWrapper=wrapper;break;}
        if(!gunplayPveTargetWrapper && skippedFallback){
            gunplayPveTargetWrapper=skippedFallback;gunplayPveTargetId=naturalSkipTarget;
            gunplayCombatProgress.clearSkipAndRestart(elapsed);
        }
        if(!gunplayPveTargetWrapper){gunplayPveTargetId=0xffffffffu;for(int i=0;monsters && i<count;++i){BYTE* wrapper=monsters[i];BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;if(unit && (~**(int**)(unit+136))>0){gunplayPveTargetWrapper=wrapper;break;}}}
        if(!gunplayNaturalPve && !gunCoverageTargetResource.empty()){
            gunplayPveTargetWrapper=nullptr;gunplayPveTargetId=0xffffffffu;
            for(int i=0;monsters && i<count;++i){
                BYTE* wrapper=monsters[i];BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;
                const auto* identity=gunCoverageIdentity(wrapper,gm);
                if(unit && (~**(int**)(unit+136))>0 && identity && identity->resource==gunCoverageTargetResource){
                    gunplayPveTargetWrapper=wrapper;gunplayPveTargetId=identity->id;break;
                }
            }
            static bool targetFoundLogged=false,targetWaitLogged=false;
            if(gunplayPveTargetWrapper && !targetFoundLogged){
                targetFoundLogged=true;fprintf(logfile,"GUNCOV targetselected id=%lu ai=%d resource=%s weaponSelection=profile\n",
                    gunplayPveTargetId,gunCoverageIdentity(gunplayPveTargetWrapper,gm)->ai,gunCoverageTargetResource.c_str());fflush(logfile);
            }else if(!gunplayPveTargetWrapper && !targetWaitLogged){
                targetWaitLogged=true;fprintf(logfile,"GUNCOV targetwaiting resource=%s\n",gunCoverageTargetResource.c_str());fflush(logfile);
            }
        }
        if(gunplayNaturalPve)gunplayFindPortal(gm,elapsed);
        static DWORD lastPveApproach=0;
        static bool approached=false;
        if(!gunplayNaturalPve && gunplayPveTargetWrapper && elapsed>=(gunplayPveScope?3500u:5000u) && elapsed<23000){DWORD id=*(DWORD*)(gunplayPveTargetWrapper+88);bool changed=id!=gunplayPveTargetId;gunplayPveTargetId=id;
            if((!gunplaySupportedEncounter || elapsed-lastPveApproach>=500) &&
               (gunplaySingleApproach?!approached:(changed || (!gunplayPveScope && elapsed-lastPveApproach>=500)))){
                lastPveApproach=elapsed;float position[3]={};gunplayPosition(*(BYTE**)(*(BYTE**)(gunplayPveTargetWrapper+20)+4),position);
                bool valid=true;
                if(gunplaySupportedEncounter){
                    reborn::cooperativeqa::Point target={position[0],position[1],position[2]};
                    auto encounter=reborn::gunplayqa::supportedEncounter(target,gunplayApproachDistance,
                        gunplayEncounterTriangles.data(),gunplayEncounterTriangles.size());
                    valid=encounter.valid;
                    fprintf(logfile,"GUNPLAY encounter ms=%lu id=%lu valid=%d direction=%u target=%.5f,%.5f,%.5f actor=%.5f,%.5f,%.5f distance=%.3f footprintChecked=1 losChecked=1 weaponHeightLosChecked=1\n",
                        elapsed,id,valid,encounter.direction,target.x,target.y,target.z,encounter.actor.x,encounter.actor.y,encounter.actor.z,gunplayApproachDistance);
                    position[0]=encounter.actor.x;position[1]=encounter.actor.y;position[2]=encounter.actor.z;
                }else{position[1]+=.2f;position[2]-=gunplayApproachDistance;}
                if(valid){approached=true;gunplayEncounterPlaced=true;
                    for(BYTE* manager:{gm,authority})if(manager)if(BYTE* player=*(BYTE**)(manager+28))((int (__thiscall*)(void*,void*,int))(battleCore+0x264e0))(player,position,0);
                    fprintf(logfile,"GUNPLAY fixture pve target id=%lu actor native-position=%.3f,%.3f,%.3f; aim and fire only from DirectInput samples\n",id,position[0],position[1],position[2]);
                }
            }}
    }
    if(gunplayNaturalPve && localProfile.scene==0)gunplayUpdateCombatProgress(elapsed);
    if(elapsed-lastSample>=(gunplayNaturalPve?1000u:100u)) {
        lastSample=elapsed;BYTE* player=*(BYTE**)(gm+28);BYTE* unit=player?*(BYTE**)(player+172):nullptr;
        BYTE* node=unit?*(BYTE**)(unit+4):nullptr;BYTE* weapon=unit?*(BYTE**)(unit+144):nullptr;
        if(gunplaySupportedEncounter && node)for(int side=0;side<2;++side){
            BYTE* manager=side?authority:gm;BYTE* actor=manager?*(BYTE**)(manager+28):nullptr;
            BYTE* body=actor?*(BYTE**)(actor+172):nullptr;BYTE* actorNode=body?*(BYTE**)(body+4):nullptr;
            if(actorNode){float position[3]={},ground=0;gunplayPosition(actorNode,position);
                reborn::cooperativeqa::Point point={position[0],position[1],position[2]};
                bool supported=reborn::gunplayqa::supportedFoot(point,gunplayEncounterTriangles.data(),gunplayEncounterTriangles.size(),ground);
                fprintf(logfile,"GUNPLAY encountersupport ms=%lu side=%d position=%.5f,%.5f,%.5f supported=%d ground=%.5f\n",
                    elapsed,side,position[0],position[1],position[2],supported,ground);
            }
        }
        if(gunplayNaturalPve){
            float position[3]={};if(node)gunplayPosition(node,position);
            float targetPosition[3]={};BYTE* selected=gunplayPveTargetWrapper?*(BYTE**)(gunplayPveTargetWrapper+20):nullptr;
            if(selected)gunplayPosition(*(BYTE**)(selected+4),targetPosition);
            fprintf(logfile,"GUNPLAY navigation ms=%lu target=%lu distance=%.3f targetPosition=%.3f,%.3f,%.3f desiredYaw=%.3f heightDifference=%.3f selectedHp=%d targetPolicy=%s towerThreat=%d\n",elapsed,gunplayPveTargetId,gunplayTargetDistance,targetPosition[0],targetPosition[1],targetPosition[2],selected?atan2f(targetPosition[0]-position[0],targetPosition[2]-position[2])*57.2957795f:0,selected?targetPosition[1]-position[1]:0,selected?~**(int**)(selected+136):-1,localProfile.scene==1?"tower-threat-nearest-fallback":"nearest",gunplayTargetTowerThreat);
            for(int slot=0;unit && slot<4;++slot)if(BYTE* item=*(BYTE**)(unit+144+slot*4))fprintf(logfile,"GUNPLAY inventory ms=%lu slot=%d index=%lu ammo=%d reserve=%d\n",elapsed,slot,*(DWORD*)(item+888),~**(int**)(item+924),~**(int**)(item+936));
            for(int side=0;side<2;++side){BYTE* manager=side?authority:gm;BYTE* pve=manager?*(BYTE**)(manager+24):nullptr;
                fprintf(logfile,"GUNPLAY progression ms=%lu side=%d state=%d scene=%d clock=%.3f npcs=%d towers=%d position=%.3f,%.3f,%.3f ended=%d saved=%d\n",elapsed,side,manager?*(int*)(manager+392):-1,manager?*(int*)(manager+364):-1,manager?*(float*)(manager+404):0,pve?*(int*)(pve+80):0,pve?*(int*)(pve+100):0,position[0],position[1],position[2],nativeMatchEnded,matchResultSaved);
            }
        }
        float scratch[3]={},rotation[3]={};if(node){float* value=((float* (__thiscall*)(void*,void*))(*(void***)node)[100/4])(node,scratch);memcpy(rotation,value,sizeof(rotation));}
        BYTE* mouse=*(BYTE**)(*(BYTE**)(battleSystem+28)+68);
        if(gunplayPveTarget)for(int side=0;side<2;++side){BYTE* manager=side?authority:gm;BYTE* pve=manager?*(BYTE**)(manager+24):nullptr;BYTE** monsters=pve?*(BYTE***)(pve+72):nullptr;int count=pve?*(int*)(pve+80):0;for(int i=0;monsters && i<count;++i){BYTE* wrapper=monsters[i];BYTE* npcUnit=wrapper?*(BYTE**)(wrapper+20):nullptr;if(npcUnit)fprintf(logfile,"GUNPLAY npc ms=%lu side=%d id=%d hp=%d type=%d\n",elapsed,side,*(int*)(wrapper+88),~**(int**)(npcUnit+136),*(int*)(wrapper+76));}}
        for(int side=0;side<2;++side){BYTE* manager=side?authority:gm;BYTE* target=manager?*(BYTE**)(manager+32):nullptr;BYTE* targetUnit=target?*(BYTE**)(target+172):nullptr;if(targetUnit)fprintf(logfile,"GUNPLAY target ms=%lu phase=%d side=%d hp=%d ap=%d playerState=%d bodyState=%d\n",elapsed,gunplayStage,side,~**(int**)(targetUnit+132),~**(int**)(targetUnit+136),*(int*)(target+220),*(int*)(targetUnit+128));}
        D3DMATRIX projection=gunplayPerspective;HRESULT projectionResult=projection._22!=0?S_OK:E_FAIL;
        fprintf(logfile,"GUNPLAY sample ms=%lu phase=%d polls=%lu shots=%lu bullets=%lu rotation=%.6f,%.6f,%.6f aim=%.6f,%.6f,%.6f scope=%d firstPerson=%d hp=%d ammo=%d state=%d mouse=%ld,%ld projection=%.6f,%.6f projectionHR=%08lx\n",elapsed,gunplayStage,gunplayPolls,gunplayShots,gunplayBullets,rotation[0],rotation[1],rotation[2],player?*(float*)(player+292):0,player?*(float*)(player+296):0,player?*(float*)(player+300):0,*(int*)(battleSystem+3904),player?player[394]:0,unit?~**(int**)(unit+132):-1,weapon?~**(int**)(weapon+924):-1,*(int*)(battleSystem+780),*(LONG*)(mouse+32),*(LONG*)(mouse+36),projection._11,projection._22,(DWORD)projectionResult);fflush(logfile);
        // Offscreen readback is a separate experiment; it may block in a GPU
        // driver and is not required for native input/ballistic verification.
    }
    if(gunplayNaturalPve && nativeMatchEnded && !gunplayEndedAt){
        gunplayEndedAt=elapsed;
        bool captureRequested=GetEnvironmentVariableA("REBORN_GUNPLAY_CAPTURE_END",nullptr,0)!=0;
        // GPU readback can block in a driver after a clean native settlement.
        // Keep it opt-in, just like the separate phase-capture experiment.
        bool captured=captureRequested && gunplayCapture(90);
        fprintf(logfile,"GUNPLAY natural ended ms=%lu saved=%d capture=%d captureRequested=%d\n",elapsed,matchResultSaved,captured,captureRequested);
    }
    bool coverageHitStop=!gunplayNaturalPve && !gunCoverageTargetResource.empty() && gunCoverageAcceptedHit;
    if(coverageHitStop)fprintf(logfile,"GUNCOV targethit stopAfterMatchedNativeChain=1 elapsed=%lu\n",elapsed);
    bool finished=coverageHitStop || (gunplayNaturalPve?((gunplayEndedAt && elapsed-gunplayEndedAt>12000) || elapsed>gunplayNaturalLimit):elapsed>(gunplayPveTarget?gunplayTargetLimit:18000u));
    if(finished){
        if(gunplayNaturalPve)fprintf(logfile,"GUNPLAY natural complete ended=%d saved=%d timedOut=%d elapsed=%lu\n",nativeMatchEnded,matchResultSaved,!gunplayEndedAt,elapsed);
        // DirectInput owns these interfaces and may depend on its exact vtable
        // during Release; restore both before native destruction.
        gunplayRestoreHooks();
        fprintf(logfile,"GUNPLAY inventory complete polls=%lu shots=%lu bullets=%lu\n",gunplayPolls,gunplayShots,gunplayBullets);fflush(logfile);return true;}
    // Bounded scheduling experiment in this disposable process only. Native
    // frame clocks and rejection branches remain unchanged.
    if(gunplayJitter && gunplayStage==3 && gunplayPolls%3==0){fprintf(logfile,"GUNPLAY scheduling fixture ms=%lu pauseMs=31\n",elapsed);Sleep(31);}
    return false;
}
#endif
