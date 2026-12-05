#pragma once
#ifdef REBORN_LOCAL_PVP_QA
#include "cooperative_natural_input.h"
#include "cooperative_visibility.h"
#include "cooperative_navigation.h"
#include "cooperative_pve_trace.h"
#include <cstdlib>
#include <intrin.h>
static void writeCode(BYTE*,const BYTE*,size_t);
static void redirectBattleCall(BYTE*,void*);
static LONG cooperativeQaAction=0,cooperativeQaValue=0;
static bool cooperativeQaEnabled() {
    char enabled[2];return sharedBattle && localProfile.mode==6 && GetEnvironmentVariableA("REBORN_PAGE_QA_COOPERATIVE_PVE",enabled,2)!=0;
}
static BYTE *cooperativeQaVisible=nullptr,*cooperativeQaAuthority=nullptr;
static BYTE* cooperativeQaDevices[2]={};
static void **cooperativeQaDeviceTables[2]={},**cooperativeQaDeviceClones[2]={};
static DWORD cooperativeQaWalkUntil=0,cooperativeQaCameraUntil=0,cooperativeQaSamples[2]={};
static DWORD cooperativeQaCameraStarted=0;
static int cooperativeQaCameraTarget=0;
static float cooperativeQaSpawn[3]={};
static bool cooperativeQaNaturalPve=false,cooperativeQaNaturalStarted=false;
static bool cooperativeQaNaturalObservedDeath=false,cooperativeQaNaturalPreferBestWeapon=false;
static bool cooperativeQaNaturalTowerThreatPolicy=false;
static DWORD cooperativeQaNaturalStart=0,cooperativeQaNaturalLastLog=0;
static DWORD cooperativeQaNaturalFloorLogAt=0;
static float cooperativeQaNaturalFirearmRange=36.f;
static volatile LONG cooperativeQaTraceSequence=0;
struct CooperativeQaFireContext {
    DWORD eventId,inputEventId,inputTarget,startedAt,inputAgeMs;int weaponIndex,member;bool localActor;
    unsigned ownerSides;BYTE* ownerManager;BYTE* ownerPlayer;
};
__declspec(thread) static CooperativeQaFireContext cooperativeQaFireContext={};
__declspec(thread) static CooperativeQaFireContext cooperativeQaWeaponContext={};
__declspec(thread) static CooperativeQaFireContext cooperativeQaLastLocalFire={};
__declspec(thread) static reborn::cooperativetrace::AttackInputState cooperativeQaAttackInput={};
__declspec(thread) static DWORD cooperativeQaAttackTarget=0xffffffffu;
__declspec(thread) static int cooperativeQaAttackWeapon=-1;
__declspec(thread) static DWORD cooperativeQaMovementMask=0;
static DWORD cooperativeQaNaturalEscapeUntil=0,cooperativeQaNaturalLastEscape=0;
static DWORD cooperativeQaNaturalDepotVisibleSince=0,cooperativeQaNaturalDepotLastClose=0,cooperativeQaNaturalDepotLastStatus=0;
static unsigned cooperativeQaNaturalDepotCloseAttempts=0;
static bool cooperativeQaNaturalDepotNativeOnly=true;
static reborn::cooperativeqa::WeaponSelectionState cooperativeQaNaturalWeaponSelection{};
static reborn::cooperativeqa::Input cooperativeQaNaturalLastInput{};
static reborn::cooperativeqa::MovementRecovery cooperativeQaNaturalMovementRecovery{};
static reborn::cooperativeqa::Pickup cooperativeQaNaturalAmmo{},cooperativeQaNaturalHealth{};
static bool cooperativeQaNaturalSeekingHealth=false;
static bool cooperativeQaNaturalRoutedHealth=true;
static bool cooperativeQaNaturalRoutedAmmo=false;
static DWORD cooperativeQaNaturalAmmoScanAt=0;
static bool cooperativeQaNaturalAmmoScanValid=false;
static std::uintptr_t cooperativeQaNaturalSelectedPickup=0;
static std::vector<reborn::cooperativeqa::CollisionTriangle> cooperativeQaStaticTriangles;
static reborn::cooperativeqa::NavigationGraph cooperativeQaNavigationGraph;
static reborn::cooperativeqa::NavigationState cooperativeQaNavigationState;
static bool cooperativeQaLoadNavigation() {
    wchar_t path[32768]={};DWORD length=GetEnvironmentVariableW(L"REBORN_COOPERATIVE_NAVIGATION",path,_countof(path));
    FILE* stream=nullptr;bool valid=false;
    if(length&&length<_countof(path)&&!_wfopen_s(&stream,path,L"rb")&&stream){
        valid=reborn::cooperativeqa::readNavigationGraph(stream,cooperativeQaNavigationGraph);fclose(stream);
    }
    fprintf(logfile,"COOPQA navigation loaded=%d nodes=%u edges=%u nativeCollisionUnchanged=1 inputOnly=1\n",
        valid,(unsigned)cooperativeQaNavigationGraph.nodes.size(),(unsigned)cooperativeQaNavigationGraph.edges.size());
    fflush(logfile);return valid;
}
struct CooperativeQaVisibility {
    DWORD id=0,observedAt=0;reborn::cooperativeqa::Point origin{},target{};bool valid=false,occluded=true;
};
static CooperativeQaVisibility cooperativeQaVisibility[512]={};
static bool cooperativeQaLoadStaticGeometry() {
    using namespace reborn::cooperativeqa;
    wchar_t path[32768]={};DWORD length=GetEnvironmentVariableW(L"REBORN_COOPERATIVE_STATIC_GEOMETRY",path,_countof(path));
    FILE* stream=nullptr;bool valid=false;char magic[4]={},sourceHash[65]={};DWORD count=0;
    if(length&&length<_countof(path)&&!_wfopen_s(&stream,path,L"rb")&&stream){
        valid=fread(magic,1,4,stream)==4&&memcmp(magic,"CQM1",4)==0&&
            fread(&count,4,1,stream)==1&&count==7728&&fread(sourceHash,1,64,stream)==64&&
            strcmp(sourceHash,"89E4184FEFB345BAC2E88112377E52E6D87357E1512B40312B7BE72AAA08BA7F")==0;
        if(valid){cooperativeQaStaticTriangles.resize(count);
            valid=fread(cooperativeQaStaticTriangles.data(),sizeof(CollisionTriangle),count,stream)==count&&fgetc(stream)==EOF;
            for(const auto& triangle:cooperativeQaStaticTriangles)
                if(!finite(triangle.a)||!finite(triangle.b)||!finite(triangle.c)){valid=false;break;}
        }
        fclose(stream);
    }
    if(!valid)cooperativeQaStaticTriangles.clear();
    fprintf(logfile,"COOPQA static-geometry loaded=%d triangles=%u sourceHash=%s nativeCollisionUnchanged=1 readOnly=1\n",
        valid,(unsigned)cooperativeQaStaticTriangles.size(),sourceHash);fflush(logfile);return valid;
}
static bool cooperativeQaStaticOccluded(reborn::cooperativeqa::Point origin,const reborn::cooperativeqa::Target& target,DWORD now) {
    using namespace reborn::cooperativeqa;auto& cached=cooperativeQaVisibility[target.id%_countof(cooperativeQaVisibility)];
    if(!cached.valid||cached.id!=target.id||(DWORD)(now-cached.observedAt)>=200u||
       horizontalSquared(origin,cached.origin)>1.0f||horizontalSquared(target.position,cached.target)>1.0f||
       fabsf(origin.y-cached.origin.y)>.5f||fabsf(target.position.y-cached.target.y)>.5f){
        cached={target.id,now,origin,target.position,true,staticOccluded(origin,target.position,
            cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size())};
    }
    return cached.occluded;
}
static DWORD cooperativeQaNextTraceEvent() { return (DWORD)InterlockedIncrement(&cooperativeQaTraceSequence); }
static unsigned cooperativeQaPickupDiagnosticRows=0;
static int cooperativeQaActiveWeaponIndex(BYTE* player) {
    BYTE* unit=player?*(BYTE**)(player+172):nullptr;int slot=unit?*(int*)(unit+0x12c):-1;
    BYTE* weapon=(unit&&slot>=0&&slot<3)?*(BYTE**)(unit+144+slot*4):nullptr;
    return weapon?(int)*(DWORD*)(weapon+888):-1;
}
static unsigned cooperativeQaLocalWeaponOwners(BYTE* weapon,BYTE*& ownerManager,BYTE*& ownerPlayer) {
    ownerManager=nullptr;ownerPlayer=nullptr;
    if(!weapon||localProfile.pvpSeat<0||localProfile.pvpSeat>=4)return 0;
    unsigned sides=0;
    BYTE* managers[2]={cooperativeQaVisible,cooperativeQaAuthority};
    for(unsigned side=0;side<2;++side){BYTE* manager=managers[side];
        BYTE* player=manager?*(BYTE**)(manager+28+localProfile.pvpSeat*4):nullptr;
        BYTE* unit=player?*(BYTE**)(player+172):nullptr;
        for(int slot=0;unit&&slot<3;++slot)if(*(BYTE**)(unit+144+slot*4)==weapon){
            if(!sides){ownerManager=manager;ownerPlayer=player;}sides|=1u<<side;break;
        }
    }
    return sides;
}
static void cooperativeQaTraceAttackEdge(bool down,DWORD now) {
    using namespace reborn::cooperativetrace;
    if(!attackTransitionNeeded(cooperativeQaAttackInput,down))return;
    DWORD event=cooperativeQaNextTraceEvent();
    observeAttackTransition(cooperativeQaAttackInput,down,event,now);
    if(down){cooperativeQaAttackTarget=cooperativeQaNaturalLastInput.target;
        cooperativeQaAttackWeapon=cooperativeQaActiveWeaponIndex(
            cooperativeQaVisible?*(BYTE**)(cooperativeQaVisible+28+localProfile.pvpSeat*4):nullptr);}
    fprintf(logfile,"COOPQA event id=%lu type=input-edge key=attack edge=%s seat=%d weapon=%d target=%lu thread=%lu tick=%lu\n",
        event,down?"down":"up",localProfile.pvpSeat,cooperativeQaAttackWeapon,cooperativeQaAttackTarget,GetCurrentThreadId(),now);fflush(logfile);
}
static void cooperativeQaTraceMovementEdges(const BYTE* keyboard,DWORD now) {
    if(!keyboard)return;
    const DWORD current=(keyboard[0x11]?1u:0u)|(keyboard[0x1e]?2u:0u)|
                        (keyboard[0x1f]?4u:0u)|(keyboard[0x20]?8u:0u);
    const DWORD changed=cooperativeQaMovementMask^current;
    static const char* names[4]={"forward","left","backward","right"};
    for(unsigned bit=0;bit<4;++bit)if(changed&(1u<<bit)){
        DWORD event=cooperativeQaNextTraceEvent();
        fprintf(logfile,"COOPQA event id=%lu type=input-edge key=%s edge=%s seat=%d thread=%lu tick=%lu\n",
            event,names[bit],(current&(1u<<bit))?"down":"up",localProfile.pvpSeat,GetCurrentThreadId(),now);
    }
    cooperativeQaMovementMask=current;
    if(changed)fflush(logfile);
}
static void cooperativeQaNaturalClearTransient() {
    using namespace reborn::cooperativeqa;
    clearWeaponSelectionPulse(cooperativeQaNaturalWeaponSelection,GetTickCount());
    cooperativeQaNaturalWeaponSelection.fireSuppressUntil=0;
    cooperativeQaNaturalLastInput={};
    cooperativeQaNaturalMovementRecovery={};
    cooperativeQaNavigationState={};
    cooperativeQaNaturalAmmo={};cooperativeQaNaturalHealth={};cooperativeQaNaturalSeekingHealth=false;
    cooperativeQaNaturalAmmoScanValid=false;cooperativeQaNaturalSelectedPickup=0;
}
static int cooperativeQaNaturalHealthMaximum(BYTE* player) {
    BYTE* role=player?*(BYTE**)(player+56):nullptr;
    DWORD* encoded=role?*(DWORD**)(role+36):nullptr;
    return encoded?reborn::cooperativeqa::nativeHealthMaximum(~*encoded,*(float*)(role+96)):0;
}
static void cooperativeQaNaturalScanPickups(
    BYTE* manager,reborn::cooperativeqa::Point origin,DWORD now) {
    using namespace reborn::cooperativeqa;
    if(!cooperativeQaNaturalAmmoScanValid||(DWORD)(now-cooperativeQaNaturalAmmoScanAt)>=750u){
        cooperativeQaNaturalAmmoScanValid=true;cooperativeQaNaturalAmmoScanAt=now;
        cooperativeQaNaturalAmmo={};cooperativeQaNaturalHealth={};
        // Retail 0x1CAE0 consumes this collection in order, and 0x18A20 applies
        // its original object pointer. Scan that collection, including the
        // world-position getter used by native collision, instead of render
        // tree traversal order. No native object is changed by this scan.
        BYTE** objects=manager?*(BYTE***)(manager+0x138):nullptr;
        DWORD count=manager?*(DWORD*)(manager+0x140):0;
        if(!objects||count>8192u)return;
        Pickup candidates[512]={};size_t used=0;
        for(DWORD i=0;i<count&&used<_countof(candidates);++i){BYTE* object=objects[i];
            if(!object)continue;
            float scratch[3]={};float* position=((float* (__thiscall*)(void*,void*))(*(void***)object)[108/4])(object,scratch);
            candidates[used++]={(std::uintptr_t)object,{position[0],position[1],position[2]},
                *(int*)(object+208),object[173]!=0,*(float*)(object+220)};
        }
        const Pickup* ammo=cooperativeQaNaturalRoutedAmmo?
            nearestRoutedAmmoPickup(cooperativeQaNavigationGraph,origin,candidates,used):
            nearestNativeAmmoPickup(origin,candidates,used);
        if(ammo)cooperativeQaNaturalAmmo=*ammo;
        const Pickup* health=cooperativeQaNaturalRoutedHealth?
            nearestRoutedHealthPickup(cooperativeQaNavigationGraph,origin,candidates,used):
            nearestNativeHealthPickup(origin,candidates,used);
        if(health)cooperativeQaNaturalHealth=*health;
    }
    // Only retain copied coordinates between scans; no cached native object is dereferenced.
}
static void cooperativeQaNaturalTarget(BYTE* gm,BYTE* player,DWORD now,reborn::cooperativeqa::Target& selected) {
    using namespace reborn::cooperativeqa;
    BYTE* body=player?*(BYTE**)(player+172):nullptr,*node=body?*(BYTE**)(body+4):nullptr;
    if(!gm||!node)return;
    // Match the world-space pickup and collision coordinates. The retail local
    // getter at +116 can differ while native transforms are being updated.
    float scratch[3]={};float* origin=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
    if(!finite({origin[0],origin[1],origin[2]}))return;
    BYTE* pve=*(BYTE**)(gm+24);if(!pve)return;
    BYTE** wrappers=*(BYTE***)(pve+72);DWORD count=*(DWORD*)(pve+80);
    Target candidates[512]={};size_t used=0;
    for(DWORD i=0;wrappers&&i<count&&used<_countof(candidates);++i){BYTE* wrapper=wrappers[i];BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;
        if(!unit||~**(int**)(unit+136)<=0)continue;BYTE* npcNode=*(BYTE**)(unit+4);if(!npcNode)continue;
        float positionScratch[3]={};float* position=((float* (__thiscall*)(void*,void*))(*(void***)npcNode)[108/4])(npcNode,positionScratch);
        if(!finite({position[0],position[1],position[2]}))continue;
        candidates[used++]={*(DWORD*)(wrapper+88),{position[0],position[1],position[2]},~**(int**)(unit+136)};
        candidates[used-1].staticOccluded=cooperativeQaStaticOccluded({origin[0],origin[1],origin[2]},candidates[used-1],now);
    }
    Point playerPosition={origin[0],origin[1],origin[2]};
    const Target* towerThreat=nullptr;
    if(cooperativeQaNaturalTowerThreatPolicy){
        BYTE** objectives=*(BYTE***)(pve+92);DWORD objectiveCount=*(DWORD*)(pve+100);
        TowerThreat towers[32]={};size_t towerCount=0;
        for(DWORD i=0;objectives&&i<min(objectiveCount,(DWORD)_countof(towers));++i){
            BYTE* wrapper=objectives[i],*tower=wrapper?*(BYTE**)(wrapper+20):nullptr;
            if(!tower||(*(BYTE***)tower)[108/4]!=battleCore+0x5da10)continue;
            float towerScratch[3]={};
            float* towerPosition=((float* (__thiscall*)(void*,void*))(*(void***)tower)[108/4])(tower,towerScratch);
            LONG health=*(LONG*)(tower+520);
            if(towerPosition&&finite({towerPosition[0],towerPosition[1],towerPosition[2]}))
                towers[towerCount++]={{towerPosition[0],towerPosition[1],towerPosition[2]},health};
        }
        towerThreat=nearestTowerThreat(playerPosition,candidates,used,towers,towerCount,12.f,36.f);
    }
    const Target* target=towerThreat?towerThreat:nearestCombatTarget(playerPosition,candidates,used);
    if(!target)return;selected=*target;selected.towerThreat=target==towerThreat;
    static DWORD lastLoggedTarget=0xffffffffu;static bool lastLoggedTowerThreat=false;
    if(selected.id!=lastLoggedTarget||selected.towerThreat!=lastLoggedTowerThreat){
        lastLoggedTarget=selected.id;lastLoggedTowerThreat=selected.towerThreat;
        fprintf(logfile,"COOPQA natural target-priority seat=%d policy=%s target=%lu towerThreat=%d position=%.3f,%.3f,%.3f tick=%lu inputOnly=1\n",
            localProfile.pvpSeat,cooperativeQaNaturalTowerThreatPolicy?"tower-threat":"current",
            selected.id,selected.towerThreat,selected.position.x,selected.position.y,selected.position.z,now);
        fflush(logfile);
    }
}
#include "cooperative_evasion_qa.h"
static reborn::cooperativeqa::Input cooperativeQaNaturalDecision(BYTE* gm,DWORD now,bool keyboardPoll=false) {
    using namespace reborn::cooperativeqa;
    Input idle{};if(!cooperativeQaNaturalPve||!gm||nativeMatchEnded||localProfile.scene!=0)return idle;
    int seat=localProfile.pvpSeat;BYTE* player=*(BYTE**)(gm+28+seat*4);BYTE* body=player?*(BYTE**)(player+172):nullptr;
    BYTE* node=body?*(BYTE**)(body+4):nullptr;if(!player||!body||!node){cooperativeQaNaturalClearTransient();return idle;}
    int health=~**(int**)(body+132);bool respawned=observeNaturalRespawn(health,cooperativeQaNaturalObservedDeath);
    if(!naturalPlayerCanAct(health)){cooperativeQaEvasionCancelDead(gm,player,now,keyboardPoll);cooperativeQaNaturalClearTransient();return idle;}
    if(respawned){cooperativeQaNaturalPreferBestWeapon=true;fprintf(logfile,"COOPQA natural respawn weapon-reevaluation=1 inputOnly=1\n");fflush(logfile);}
    Weapon weapons[3]={};
    for(int i=0;i<3;++i)if(BYTE* weapon=*(BYTE**)(body+144+i*4))weapons[i]={~**(int**)(weapon+924),~**(int**)(weapon+936),(int)*(DWORD*)(weapon+888)};
    float scratch[3]={};float* position=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
    Point origin={position[0],position[1],position[2]};
    Input probe{};if(cooperativeQaEvasionProbeInput(probe,gm,player,origin,*(float*)(player+296),now,keyboardPoll))return probe;
    bool needsAmmo=needsAmmoResupply(weapons,_countof(weapons));
    int healthMaximum=cooperativeQaNaturalHealthMaximum(player);
    cooperativeQaNaturalSeekingHealth=needsHealthResupply(health,healthMaximum,cooperativeQaNaturalSeekingHealth);
    if(needsAmmo||cooperativeQaNaturalSeekingHealth)cooperativeQaNaturalScanPickups(gm,origin,now);
    else{cooperativeQaNaturalAmmoScanValid=false;cooperativeQaNaturalAmmo={};cooperativeQaNaturalHealth={};}
    const Pickup* pickup=cooperativeQaNaturalSeekingHealth&&cooperativeQaNaturalHealth.id?&cooperativeQaNaturalHealth:
        needsAmmo&&cooperativeQaNaturalAmmo.id?&cooperativeQaNaturalAmmo:nullptr;
    bool healing=pickup&&healthPickupKind(pickup->kind);
    if(pickup&&pickup->id!=cooperativeQaNaturalSelectedPickup){
        fprintf(logfile,"COOPQA natural resupply-selection seat=%d object=%p kind=%d origin=%.3f,%.3f,%.3f goal=%.3f,%.3f,%.3f distanceXZ=%.3f primaryAmmo=%d primaryReserve=%d tick=%lu source=native-collection worldPosition=1 supply=%s health=%d healthMaximum=%d healthRoute=%s inputOnly=1\n",
            seat,(void*)pickup->id,pickup->kind,origin.x,origin.y,origin.z,
            pickup->position.x,pickup->position.y,pickup->position.z,
            std::sqrt(horizontalSquared(origin,pickup->position)),weapons[0].ammo,weapons[0].reserve,now,
            healing?"health":"ammo",health,healthMaximum,cooperativeQaNaturalRoutedHealth?"routed":"same-layer");
        fflush(logfile);
    }
    cooperativeQaNaturalSelectedPickup=pickup?pickup->id:0;
    Target target{};if(!pickup)cooperativeQaNaturalTarget(gm,player,now,target);
    if(!pickup&&target.health<=0){cooperativeQaNaturalClearTransient();return idle;}
    int activeSlot=*(int*)(body+0x12c);
    int wanted=pickup?(healing?chooseCombatWeapon(weapons,_countof(weapons),activeSlot):chooseResupplyWeapon(weapons,_countof(weapons))):
        cooperativeQaNaturalPreferBestWeapon?chooseRespawnWeapon(weapons,_countof(weapons),activeSlot):chooseCombatWeapon(weapons,_countof(weapons),activeSlot);
    int previousWanted=cooperativeQaNaturalWeaponSelection.slot;
    bool selectionChanged=wanted>=0&&wanted!=previousWanted;
    bool selectionRequested=updateWeaponSelection(cooperativeQaNaturalWeaponSelection,wanted,activeSlot,now);
    if(selectionRequested){
        fprintf(logfile,"COOPQA natural weapon-select-request seat=%d slot=%d index=%d ammo=%d reserve=%d activeSlot=%d reason=%s inputOnly=1\n",
                seat,wanted,weapons[wanted].index,weapons[wanted].ammo,weapons[wanted].reserve,activeSlot,
                cooperativeQaNaturalPreferBestWeapon?"respawn-reevaluation":selectionChanged?"decision-change":"active-mismatch-retry");
    }
    if(cooperativeQaNaturalPreferBestWeapon&&wanted>=0&&activeSlot==wanted)cooperativeQaNaturalPreferBestWeapon=false;
    Weapon weapon=validCombatSlot(weapons,_countof(weapons),activeSlot)?weapons[activeSlot]:Weapon{};
    int scope=*(int*)(battleSystem+3904);float sensitivity=*(float*)(battleSystem+4932)*(scope?(*(float*)(battleSystem+5040)*(scope==1?.25f:.15f)+.1f):(*(float*)(battleSystem+5036)*.8f+.2f));
    bool semi=(weapon.index>=14&&weapon.index<=18)||weapon.index==24||weapon.index==25||weapon.index==0;
    Input decision=pickup?approachSupplyPickup(origin,*(float*)(player+296),*(float*)(player+292),sensitivity,pickup,healing):
        aimAndMove(origin,*(float*)(player+296),*(float*)(player+292),sensitivity,
                   target.health>0?&target:nullptr,weapon,now-cooperativeQaNaturalStart,semi,cooperativeQaNaturalFirearmRange);
    if(healing&&cooperativeQaNaturalRoutedHealth)
        decision=approachRoutedHealthPickup(cooperativeQaNavigationGraph,origin,*(float*)(player+296),
            *(float*)(player+292),sensitivity,pickup,now,cooperativeQaNavigationState);
    else if(pickup&&!healing&&cooperativeQaNaturalRoutedAmmo)
        decision=approachRoutedAmmoPickup(cooperativeQaNavigationGraph,origin,*(float*)(player+296),
            *(float*)(player+292),sensitivity,pickup,now,cooperativeQaNavigationState);
    decision=closeRangeMovementPulse(decision,now-cooperativeQaNaturalStart,tacticalKnifeIndex(weapon.index));
    suppressFireUntil(decision,now,cooperativeQaNaturalWeaponSelection.fireSuppressUntil);
    gateCombatInput(decision,weapons,_countof(weapons),wanted,activeSlot);
    Point waypoint{};bool wantsRoute=pickup||target.staticOccluded||decision.distance>30.f||
        (tacticalKnifeIndex(weapon.index)&&decision.horizontalDistance>1.8f);
    if(wantsRoute&&navigationWaypoint(cooperativeQaNavigationGraph,origin,decision.targetPosition,now,cooperativeQaNavigationState,waypoint)){
        decision=moveTowardWaypoint(decision,origin,*(float*)(player+296),waypoint);
        // Recovery compares progress against the path point, including detours
        // that initially move away from the enemy. Combat observations retain
        // their original target, distance, aim and fire gate.
        Input progress=decision;progress.targetPosition=waypoint;
        progress.horizontalDistance=std::sqrt(horizontalSquared(origin,waypoint));
        progress=recoverStalledMovement(progress,origin,now,cooperativeQaNaturalMovementRecovery,true,seat!=0);
        decision.forward=progress.forward;decision.backward=progress.backward;
        decision.left=progress.left;decision.right=progress.right;decision.recovery=progress.recovery;
    }else{
        if(!wantsRoute)cooperativeQaNavigationState={};
        decision=recoverStalledMovement(decision,origin,now,cooperativeQaNaturalMovementRecovery,
                                      pickup||target.staticOccluded||tacticalKnifeIndex(weapon.index),seat!=0);
    }
    Input requestedMovement=decision;float movementYaw=*(float*)(player+296);
    decision=guardSupportedMovement(decision,origin,movementYaw,cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size());
    if(keyboardPoll&&decision.groundClipped&&(DWORD)(now-cooperativeQaNaturalFloorLogAt)>=200u){
        cooperativeQaNaturalFloorLogAt=now;
        Point requestedDirection=nativeMovementDirection(requestedMovement,movementYaw),chosenDirection=nativeMovementDirection(decision,movementYaw);
        fprintf(logfile,"COOPQA floor-guard seat=%d position=%.4f,%.4f,%.4f yaw=%.4f requested=%d,%d,%d,%d chosen=%d,%d,%d,%d requestedDirection=%.4f,%.4f,%.4f chosenDirection=%.4f,%.4f,%.4f alignment=%.4f nativeMovement=%.4f,%.4f clock=%.6f tick=%lu scope=ordinary-keyboard-plan inputOnly=1\n",
            seat,origin.x,origin.y,origin.z,movementYaw,requestedMovement.forward,requestedMovement.backward,requestedMovement.left,requestedMovement.right,
            decision.forward,decision.backward,decision.left,decision.right,requestedDirection.x,requestedDirection.y,requestedDirection.z,
            chosenDirection.x,chosenDirection.y,chosenDirection.z,dot(requestedDirection,chosenDirection),
            *(float*)(player+204),*(float*)(player+208),*(float*)(gm+396),now);fflush(logfile);
    }
    cooperativeQaEvasionTryAutomatic(decision,gm,player,origin,now,keyboardPoll);return decision;
}
static void cooperativeQaObservePickups(BYTE* manager,int side,const float* origin,bool needed,DWORD now) {
    BYTE* scene=manager?*(BYTE**)(manager+8):nullptr;if(!scene)return;
    BYTE* root=((BYTE* (__thiscall*)(void*))(*(void***)scene)[156/4])(scene);
    std::vector<BYTE*> nodes;if(root)nodes.push_back(root);
    unsigned items=0,supported=0,availableCount=0,nearby=0;
    for(size_t i=0;i<nodes.size()&&i<8192;++i){BYTE* node=nodes[i];
        int type=((int (__thiscall*)(void*))(*(void***)node)[140/4])(node);
        if(type==0x1000e){
            int kind=*(int*)(node+208);bool available=node[173]!=0;float cooldown=*(float*)(node+220);
            float scratch[3]={};float* position=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
            float dx=position[0]-origin[0],dz=position[2]-origin[2],height=position[1]-origin[1];
            float distance=sqrtf(dx*dx+dz*dz);
            bool ammo=reborn::cooperativeqa::ammoPickupKind(kind),active=available&&cooldown<=0;
            ++items;if(ammo)++supported;if(ammo&&active)++availableCount;
            if(ammo&&active&&distance<2&&fabsf(height)<3)++nearby;
            if(cooperativeQaPickupDiagnosticRows<4096){
                ++cooperativeQaPickupDiagnosticRows;
                fprintf(logfile,"COOPQA pickup-observation seat=%d side=%d object=%p kind=%d ammoKind=%d available=%d cooldown=%.3f active=%d distanceXZ=%.3f heightDelta=%.3f position=%.3f,%.3f,%.3f reachability=unknown tick=%lu readOnly=1\n",
                    localProfile.pvpSeat,side,(void*)node,kind,ammo,available,cooldown,active,distance,height,position[0],position[1],position[2],now);
            }
        }
        BYTE* sentinel=node+128;BYTE* link=*(BYTE**)sentinel;
        for(unsigned count=0;link&&link!=sentinel&&count<8192&&nodes.size()<8192;++count){
            BYTE* child=*(BYTE**)(link+8);if(child)nodes.push_back(child);link=*(BYTE**)link;
        }
    }
    fprintf(logfile,"COOPQA pickup-scan seat=%d side=%d needed=%d items=%u supported=%u activeAmmo=%u nearbyAmmo=%u nodes=%u truncated=%d diagnosticRows=%u tick=%lu readOnly=1\n",
        localProfile.pvpSeat,side,needed,items,supported,availableCount,nearby,(unsigned)nodes.size(),nodes.size()>=8192,cooperativeQaPickupDiagnosticRows,now);
}
static void cooperativeQaNaturalLogSample(BYTE* gm,const BYTE* keyboard,DWORD now) {
    using namespace reborn::cooperativeqa;
    if(now-cooperativeQaNaturalLastLog<3000)return;cooperativeQaNaturalLastLog=now;
    int seat=localProfile.pvpSeat;BYTE* player=gm?*(BYTE**)(gm+28+seat*4):nullptr;
    BYTE* unit=player?*(BYTE**)(player+172):nullptr;BYTE* node=unit?*(BYTE**)(unit+4):nullptr;float scratch[3]={},position[3]={};
    if(node)memcpy(position,((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch),sizeof(position));
    Weapon observed[3]={};
    for(int slot=0;unit&&slot<3;++slot)if(BYTE* item=*(BYTE**)(unit+144+slot*4))
        observed[slot]={~**(int**)(item+924),~**(int**)(item+936),(int)*(DWORD*)(item+888)};
    int targetHp=-1;float targetPosition[3]={};bool targetPositionValid=false;
    BYTE* pve=gm?*(BYTE**)(gm+24):nullptr;BYTE** wrappers=pve?*(BYTE***)(pve+72):nullptr;
    DWORD count=pve?*(DWORD*)(pve+80):0;
    for(DWORD i=0;wrappers&&i<count;++i)if(wrappers[i]&&*(DWORD*)(wrappers[i]+88)==cooperativeQaNaturalLastInput.target){
        BYTE* target=*(BYTE**)(wrappers[i]+20);if(target){targetHp=~**(int**)(target+136);BYTE* targetNode=*(BYTE**)(target+4);
            if(targetNode){float targetScratch[3]={};memcpy(targetPosition,((float* (__thiscall*)(void*,void*))(*(void***)targetNode)[108/4])(targetNode,targetScratch),sizeof(targetPosition));targetPositionValid=true;}}
        break;
    }
    int requestedIndex=cooperativeQaNaturalWeaponSelection.slot>=0&&cooperativeQaNaturalWeaponSelection.slot<3?observed[cooperativeQaNaturalWeaponSelection.slot].index:-1;
    int activeSlot=unit?*(int*)(unit+0x12c):-1;int activeIndex=-1;
    BYTE* activeWeapon=(unit&&activeSlot>=0&&activeSlot<3)?*(BYTE**)(unit+144+activeSlot*4):nullptr;
    if(activeWeapon)activeIndex=(int)*(DWORD*)(activeWeapon+888);
    int f=keyboard?keyboard[0x11]:0,b=keyboard?keyboard[0x1f]:0;
    int l=keyboard?keyboard[0x1e]:0,r=keyboard?keyboard[0x20]:0;
    BYTE* system=*(BYTE**)(battleCore+0x19c92c),*ui=system?*(BYTE**)(system+0xe90):nullptr;
    BYTE* depot=ui?*(BYTE**)(ui+112):nullptr;
    fprintf(logfile,"COOPQA natural sample seat=%d target=%lu targetHp=%d targetPosValid=%d targetPosition=%.3f,%.3f,%.3f distance=%.3f horizontal=%.3f vertical=%.3f yawError=%.3f pitchError=%.3f mouse=%d,%d moving=%d firing=%d requestedSlot=%d requestedIndex=%d activeSlot=%d activeIndex=%d slot0=%d:%d:%d slot1=%d:%d:%d slot2=%d:%d:%d playerHp=%d position=%.3f,%.3f,%.3f deliveredKeys=%d,%d,%d,%d recovery=%d resupply=%d pickup=%p pickupKind=%d goalPosition=%.3f,%.3f,%.3f recoveryAttempts=%u staticOccluded=%d towerThreat=%d navigating=%d waypoint=%.3f,%.3f,%.3f routeCursor=%u routeNodes=%u groundClipped=%d firstPerson=%u tick=%lu ms=%lu healing=%d healthMaximum=%d nativeClock=%.6f managerState392=%lu ui204=%d depot324=%d depot325=%d firearmRange=%.3f observationReadOnly=1 inputOnly=1\n",
        seat,cooperativeQaNaturalLastInput.target,targetHp,targetPositionValid,targetPosition[0],targetPosition[1],targetPosition[2],cooperativeQaNaturalLastInput.distance,
        cooperativeQaNaturalLastInput.horizontalDistance,cooperativeQaNaturalLastInput.verticalDifference,
        cooperativeQaNaturalLastInput.yawError,cooperativeQaNaturalLastInput.pitchError,
        cooperativeQaNaturalLastInput.mouseX,cooperativeQaNaturalLastInput.mouseY,
        cooperativeQaNaturalLastInput.forward||cooperativeQaNaturalLastInput.backward||cooperativeQaNaturalLastInput.left||cooperativeQaNaturalLastInput.right,
        cooperativeQaNaturalLastInput.fire,cooperativeQaNaturalWeaponSelection.slot,requestedIndex,activeSlot,activeIndex,
        observed[0].index,observed[0].ammo,observed[0].reserve,observed[1].index,observed[1].ammo,observed[1].reserve,
        observed[2].index,observed[2].ammo,observed[2].reserve,unit?~**(int**)(unit+132):-1,
        position[0],position[1],position[2],f,b,l,r,cooperativeQaNaturalLastInput.recovery,
        cooperativeQaNaturalLastInput.resupply,(void*)cooperativeQaNaturalLastInput.pickup,
        cooperativeQaNaturalLastInput.healing?cooperativeQaNaturalHealth.kind:cooperativeQaNaturalAmmo.kind,
        cooperativeQaNaturalLastInput.targetPosition.x,cooperativeQaNaturalLastInput.targetPosition.y,cooperativeQaNaturalLastInput.targetPosition.z,
        cooperativeQaNaturalMovementRecovery.stalledAttempts,cooperativeQaNaturalLastInput.staticOccluded,
        cooperativeQaNaturalLastInput.towerThreat,cooperativeQaNaturalLastInput.navigating,
        cooperativeQaNaturalLastInput.waypoint.x,cooperativeQaNaturalLastInput.waypoint.y,cooperativeQaNaturalLastInput.waypoint.z,
        (unsigned)cooperativeQaNavigationState.cursor,(unsigned)cooperativeQaNavigationState.path.size(),
        cooperativeQaNaturalLastInput.groundClipped,player?player[394]:0,now,now-cooperativeQaNaturalStart,
        cooperativeQaNaturalLastInput.healing,cooperativeQaNaturalHealthMaximum(player),
        gm?*(float*)(gm+396):-1.f,gm?*(DWORD*)(gm+392):0xffffffffu,
        ui?ui[204]:-1,depot?depot[324]:-1,depot?depot[325]:-1,cooperativeQaNaturalFirearmRange);
    if(cooperativeQaNaturalPve&&node){
        bool needed=needsAmmoResupply(observed,_countof(observed));
        cooperativeQaObservePickups(gm,0,position,needed,now);
        if(cooperativeQaAuthority&&cooperativeQaAuthority!=gm)
            cooperativeQaObservePickups(cooperativeQaAuthority,1,position,needed,now);
    }
    fflush(logfile);
}
static bool cooperativeQaNaturalDismissDepot(BYTE* gm,BYTE* depot,BYTE* data,DWORD now) {
    BYTE* ui=*(BYTE**)(battleSystem+3728);
    if(!depot || (!depot[324] && !depot[325])){
        if(cooperativeQaNaturalDepotVisibleSince){
            fprintf(logfile,"COOPQA natural depot-hidden seat=%d inputPermit=%u nativeOnly=%d tick=%lu ms=%lu readOnly=1\n",
                localProfile.pvpSeat,ui?(unsigned)ui[204]:0,cooperativeQaNaturalDepotNativeOnly,now,now-cooperativeQaNaturalStart);fflush(logfile);
        }
        cooperativeQaNaturalDepotVisibleSince=0;cooperativeQaNaturalDepotCloseAttempts=0;
        return false;
    }
    if(!cooperativeQaNaturalDepotVisibleSince)cooperativeQaNaturalDepotVisibleSince=now;
    bool busy=((char (__thiscall*)(void*))(battleCore+0x4a1d0))(depot)!=0;
    if(!busy){
        if(!cooperativeQaNaturalDepotNativeOnly&&(LONG)(cooperativeQaNaturalEscapeUntil-now)>0)((BYTE*)data)[0x01]=0x80;
        else if(!cooperativeQaNaturalDepotNativeOnly&&(DWORD)(now-cooperativeQaNaturalLastEscape)>=800){
            cooperativeQaNaturalLastEscape=now;cooperativeQaNaturalEscapeUntil=now+150;
            ((BYTE*)data)[0x01]=0x80;
        }
        // The tested child close animation restores native input permission.
        // Legacy mode retains the old Escape pulses as a same-build control.
        if((DWORD)(now-cooperativeQaNaturalDepotVisibleSince)>=1600 &&
           cooperativeQaNaturalDepotCloseAttempts<3 &&
           (DWORD)(now-cooperativeQaNaturalDepotLastClose)>=1000){
            cooperativeQaNaturalDepotLastClose=now;++cooperativeQaNaturalDepotCloseAttempts;
            unsigned permitBefore=ui?ui[204]:0;
            ((void (__thiscall*)(void*))(battleCore+0x4a2a0))(depot);
            bool stillVisible=depot[324]||depot[325];
            fprintf(logfile,"COOPQA natural depot-native-close seat=%d attempt=%u busy=%d stillVisible=%d nativeOnly=%d inputPermitBefore=%u inputPermitAfter=%u tick=%lu ms=%lu inputOnly=1\n",
                    localProfile.pvpSeat,cooperativeQaNaturalDepotCloseAttempts,busy,stillVisible,cooperativeQaNaturalDepotNativeOnly,
                    permitBefore,ui?(unsigned)ui[204]:0,now,now-cooperativeQaNaturalStart);fflush(logfile);
            if(!stillVisible)return cooperativeQaNaturalDismissDepot(gm,depot,data,now);
        }
    }
    if((DWORD)(now-cooperativeQaNaturalDepotLastStatus)>=1000){
        cooperativeQaNaturalDepotLastStatus=now;
        fprintf(logfile,"COOPQA natural depot-state visible=%d,%d busy=%d escapeDown=%d nativeCloseAttempts=%u inputPermit=%u tick=%lu ms=%lu inputOnly=1\n",
                depot[324]!=0,depot[325]!=0,busy,((BYTE*)data)[0x01]!=0,cooperativeQaNaturalDepotCloseAttempts,
                ui?(unsigned)ui[204]:0,now,now-cooperativeQaNaturalStart);fflush(logfile);
    }
    cooperativeQaNaturalLogSample(gm,data,now);
    return true;
}
// Isolated QA devices only: retail bindings, collision, camera and networking
// consume these samples; no global keyboard or physical mouse input is sent.
static HRESULT WINAPI cooperativeQaDeviceState(void* device,DWORD size,void* data) {
    if(!data)return E_POINTER;
    memset(data,0,size);DWORD now=GetTickCount();
    if(device==cooperativeQaDevices[0] && size>=16){
        ++cooperativeQaSamples[0];
        if(cooperativeQaNaturalPve){
            if(!nativeMatchEnded){cooperativeQaNaturalLastInput=cooperativeQaNaturalDecision(cooperativeQaVisible,now);
                ((LONG*)data)[0]=cooperativeQaNaturalLastInput.mouseX;((LONG*)data)[1]=cooperativeQaNaturalLastInput.mouseY;
                if(cooperativeQaNaturalLastInput.fire)((BYTE*)data)[12]=0x80;
            }
            cooperativeQaTraceAttackEdge(((BYTE*)data)[12]!=0,now);
            return S_OK;
        }
        BYTE* player=cooperativeQaVisible?*(BYTE**)(cooperativeQaVisible+28+localProfile.pvpSeat*4):nullptr;
        if(player && player[394]==cooperativeQaCameraTarget)cooperativeQaCameraUntil=0;
        if(!nativeMatchEnded && (LONG)(cooperativeQaCameraUntil-now)>0){
            // Begin on an actual device poll and retry distinct press/release
            // edges when a loading frame or a retail UI animation consumes one.
            if(!cooperativeQaCameraStarted)cooperativeQaCameraStarted=now;
            if((now-cooperativeQaCameraStarted)%1000<250)((BYTE*)data)[14]=0x80;
        }
    }else if(device==cooperativeQaDevices[1] && size>=256){
        ++cooperativeQaSamples[1];
        if(cooperativeQaNaturalPve){
            if(nativeMatchEnded)return S_OK;
            BYTE* ui=*(BYTE**)(battleSystem+3728),*depot=ui?*(BYTE**)(ui+112):nullptr;
            if(cooperativeQaNaturalDismissDepot(cooperativeQaVisible,depot,(BYTE*)data,now))return S_OK;
            cooperativeQaNaturalLastInput=cooperativeQaNaturalDecision(cooperativeQaVisible,now,true);
            if(cooperativeQaNaturalLastInput.valid&&cooperativeQaNaturalWeaponSelection.slot>=0&&
               cooperativeQaNaturalWeaponSelection.slot<3&&weaponSelectionPulseActive(cooperativeQaNaturalWeaponSelection,now))
                ((BYTE*)data)[0x02+cooperativeQaNaturalWeaponSelection.slot]=0x80;
            if(cooperativeQaNaturalLastInput.forward)((BYTE*)data)[0x11]=0x80;
            if(cooperativeQaNaturalLastInput.backward)((BYTE*)data)[0x1f]=0x80;
            if(cooperativeQaNaturalLastInput.left)((BYTE*)data)[0x1e]=0x80;
            if(cooperativeQaNaturalLastInput.right)((BYTE*)data)[0x20]=0x80;
            if(cooperativeQaNaturalLastInput.reload)((BYTE*)data)[0x13]=0x80;
            if(cooperativeQaNaturalLastInput.evade)((BYTE*)data)[0x12]=0x80;
            cooperativeQaEvasionTraceKey((BYTE*)data,now);
            cooperativeQaTraceMovementEdges((BYTE*)data,now);
            cooperativeQaNaturalLogSample(cooperativeQaVisible,(BYTE*)data,now);
            return S_OK;
        }
        if(!nativeMatchEnded && (LONG)(cooperativeQaWalkUntil-now)>0)((BYTE*)data)[0x11]=0x80;
    }
    return S_OK;
}
static char (__thiscall* cooperativeQaOriginalFire)(void*,void*,void*,int);
static int (__thiscall* cooperativeQaOriginalBullet)(void*,void*,void*,int);
using CooperativeQaDamage=void (__thiscall*)(void*,void*,unsigned,void*,void*,int,int,int,int,int,int,int,int,int);
static CooperativeQaDamage cooperativeQaOriginalDamage;
using CooperativeQaWeaponAction=char (__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD);
static CooperativeQaWeaponAction cooperativeQaOriginalWeaponAction;
using CooperativeQaPickupApply=int (__thiscall*)(void*,void*);
static CooperativeQaPickupApply cooperativeQaOriginalPickupApply;
using CooperativeQaPickupKindApply=int (__thiscall*)(void*,int);
static CooperativeQaPickupKindApply cooperativeQaOriginalPickupKindApply;
struct CooperativeQaPickupScope { BYTE* object;DWORD event;int kind; };
__declspec(thread) static CooperativeQaPickupScope cooperativeQaPickupScope={};
static void cooperativeQaReadInventory(BYTE* player,reborn::cooperativeqa::Weapon (&weapons)[3]) {
    BYTE* body=player?*(BYTE**)(player+172):nullptr;
    for(int slot=0;body&&slot<3;++slot)if(BYTE* weapon=*(BYTE**)(body+144+slot*4))
        weapons[slot]={~**(int**)(weapon+924),~**(int**)(weapon+936),(int)*(DWORD*)(weapon+888)};
}
static int __fastcall cooperativeQaPickupApply(BYTE* player,void*,BYTE* pickup) {
    using namespace reborn::cooperativeqa;
    DWORD event=cooperativeQaNextTraceEvent(),now=GetTickCount();
    DWORD returnRva=(DWORD)((BYTE*)_ReturnAddress()-(BYTE*)battleCore);
    int side=-1,member=-1;BYTE* managers[2]={cooperativeQaVisible,cooperativeQaAuthority};
    for(int which=0;which<2;++which)for(int seat=0;managers[which]&&seat<4;++seat)
        if(*(BYTE**)(managers[which]+28+seat*4)==player){side=which;member=seat;}
    Weapon before[3]={},after[3]={};cooperativeQaReadInventory(player,before);
    int kind=pickup?*(int*)(pickup+208):-1;Point position{};
    if(pickup){float scratch[3]={};float* value=((float* (__thiscall*)(void*,void*))(*(void***)pickup)[108/4])(pickup,scratch);
        position={value[0],value[1],value[2]};}
    // The retail entry loads kind from pickup+0xD0 then tail-calls 0x2BB20.
    // Observe inventory only across that unmodified call; object disposal is
    // performed by its caller after this scope has returned.
    CooperativeQaPickupScope previous=cooperativeQaPickupScope;
    cooperativeQaPickupScope={pickup,event,kind};
    int result=cooperativeQaOriginalPickupApply(player,pickup);
    cooperativeQaPickupScope=previous;
    cooperativeQaReadInventory(player,after);
    bool changed=false;for(int slot=0;slot<3;++slot)changed|=before[slot].ammo!=after[slot].ammo||
        before[slot].reserve!=after[slot].reserve||before[slot].index!=after[slot].index;
    fprintf(logfile,"COOPQA event id=%lu type=pickup-apply returnRva=%08lx side=%d member=%d localActor=%d object=%p kind=%d position=%.3f,%.3f,%.3f before0=%d:%d:%d after0=%d:%d:%d before1=%d:%d:%d after1=%d:%d:%d before2=%d:%d:%d after2=%d:%d:%d inventoryChanged=%d result=%d thread=%lu tick=%lu callScope=native-apply readOnly=1\n",
        event,returnRva,side,member,member==localProfile.pvpSeat,(void*)pickup,kind,position.x,position.y,position.z,
        before[0].index,before[0].ammo,before[0].reserve,after[0].index,after[0].ammo,after[0].reserve,
        before[1].index,before[1].ammo,before[1].reserve,after[1].index,after[1].ammo,after[1].reserve,
        before[2].index,before[2].ammo,before[2].reserve,after[2].index,after[2].ammo,after[2].reserve,
        changed,result,GetCurrentThreadId(),now);fflush(logfile);return result;
}
static int __fastcall cooperativeQaPickupKindApply(BYTE* player,void*,int kind) {
    using namespace reborn::cooperativeqa;
    DWORD event=cooperativeQaNextTraceEvent(),now=GetTickCount();
    DWORD returnRva=(DWORD)((BYTE*)_ReturnAddress()-(BYTE*)battleCore);
    int side=-1,member=-1;BYTE* managers[2]={cooperativeQaVisible,cooperativeQaAuthority};
    for(int which=0;which<2;++which)for(int seat=0;managers[which]&&seat<4;++seat)
        if(*(BYTE**)(managers[which]+28+seat*4)==player){side=which;member=seat;}
    Weapon before[3]={},after[3]={};cooperativeQaReadInventory(player,before);
    BYTE* body=player?*(BYTE**)(player+172):nullptr;
    int healthBefore=body?~**(int**)(body+132):-1;
    bool objectScope=cooperativeQaPickupScope.event&&cooperativeQaPickupScope.kind==kind;
    BYTE* object=objectScope?cooperativeQaPickupScope.object:nullptr;
    bool selected=side==0&&member==localProfile.pvpSeat&&object&&
        cooperativeQaNaturalLastInput.resupply&&cooperativeQaNaturalLastInput.pickup==(std::uintptr_t)object;
    int result=cooperativeQaOriginalPickupKindApply(player,kind);
    cooperativeQaReadInventory(player,after);
    body=player?*(BYTE**)(player+172):nullptr;int healthAfter=body?~**(int**)(body+132):-1;
    bool changed=false;for(int slot=0;slot<3;++slot)changed|=before[slot].ammo!=after[slot].ammo||
        before[slot].reserve!=after[slot].reserve||before[slot].index!=after[slot].index;
    fprintf(logfile,"COOPQA event id=%lu type=pickup-kind-apply returnRva=%08lx side=%d member=%d localActor=%d object=%p kind=%d parentPickup=%lu parentLink=%s policyLink=%s healthBefore=%d healthAfter=%d before0=%d:%d:%d after0=%d:%d:%d before1=%d:%d:%d after1=%d:%d:%d before2=%d:%d:%d after2=%d:%d:%d inventoryChanged=%d result=%d thread=%lu tick=%lu callScope=native-kind-apply readOnly=1\n",
        event,returnRva,side,member,member==localProfile.pvpSeat,(void*)object,kind,
        objectScope?cooperativeQaPickupScope.event:0,objectScope?"nested-object":"direct-kind",
        selected?"exact-object":"none",healthBefore,healthAfter,
        before[0].index,before[0].ammo,before[0].reserve,after[0].index,after[0].ammo,after[0].reserve,
        before[1].index,before[1].ammo,before[1].reserve,after[1].index,after[1].ammo,after[1].reserve,
        before[2].index,before[2].ammo,before[2].reserve,after[2].index,after[2].ammo,after[2].reserve,
        changed,result,GetCurrentThreadId(),now);fflush(logfile);return result;
}
static char __fastcall cooperativeQaFire(BYTE* player,void*,float* origin,float* angles,int tick) {
    int side=-1,member=-1;
    for(int s=0;s<2;++s)for(int i=0;i<4;++i)if(player==*(BYTE**)((s?cooperativeQaAuthority:cooperativeQaVisible)+28+i*4)){side=s;member=i;}
    BYTE* unit=player?*(BYTE**)(player+172):nullptr;
    int activeSlot=unit?*(int*)(unit+0x12c):-1;int activeIndex=-1;
    BYTE* activeWeapon=(unit&&activeSlot>=0&&activeSlot<3)?*(BYTE**)(unit+144+activeSlot*4):nullptr;
    if(activeWeapon)activeIndex=(int)*(DWORD*)(activeWeapon+888);
    BYTE* localPlayer=cooperativeQaVisible&&localProfile.pvpSeat>=0&&localProfile.pvpSeat<4?
        *(BYTE**)(cooperativeQaVisible+28+localProfile.pvpSeat*4):nullptr;
    bool localActor=player&&player==localPlayer;DWORD now=GetTickCount(),event=cooperativeQaNextTraceEvent();
    reborn::cooperativetrace::AttackCandidate candidate=reborn::cooperativetrace::recentAttackCandidate(
        cooperativeQaAttackInput,localActor&&activeIndex==20,now,2500);
    CooperativeQaFireContext previous=cooperativeQaFireContext;
    cooperativeQaFireContext={event,candidate.matched?candidate.event:0,
        candidate.matched?cooperativeQaAttackTarget:0xffffffffu,now,candidate.matched?candidate.ageMs:0,
        activeIndex,member,localActor,side>=0?1u<<side:0u,
        side==0?cooperativeQaVisible:side==1?cooperativeQaAuthority:nullptr,player};
    DWORD returnRva=(DWORD)((BYTE*)_ReturnAddress()-(BYTE*)battleCore);
    char fired=cooperativeQaOriginalFire(player,origin,angles,tick);
    if(localActor&&activeIndex==20)cooperativeQaLastLocalFire=cooperativeQaFireContext;
    cooperativeQaFireContext=previous;
    fprintf(logfile,"COOPQA fire trace event=%lu returnRva=%08lx side=%d member=%d localActor=%d fired=%d activeSlot=%d activeIndex=%d inputLink=%s inputEvent=%lu inputAgeMs=%lu inputTarget=%lu thread=%lu tick=%d\n",
        event,returnRva,side,member,localActor,fired,activeSlot,activeIndex,
        candidate.matched?"near-time-candidate":"none",candidate.event,candidate.ageMs,
        candidate.matched?cooperativeQaAttackTarget:0xffffffffu,GetCurrentThreadId(),tick);return fired;
}
static char __fastcall cooperativeQaWeaponAction(BYTE* weapon,void*,DWORD arg0,DWORD arg1,DWORD arg2,DWORD arg3,DWORD arg4,DWORD arg5) {
    DWORD returnRva=(DWORD)((BYTE*)_ReturnAddress()-(BYTE*)battleCore),now=GetTickCount();
    int weaponIndex=weapon?(int)*(DWORD*)(weapon+888):-1;DWORD event=cooperativeQaNextTraceEvent();
    BYTE* ownerManager=nullptr,*ownerPlayer=nullptr;
    unsigned ownerSides=cooperativeQaLocalWeaponOwners(weapon,ownerManager,ownerPlayer);
    bool localWeapon=ownerSides!=0;
    reborn::cooperativetrace::AttackCandidate candidate=reborn::cooperativetrace::recentAttackCandidate(
        cooperativeQaAttackInput,localWeapon,now,2500);
    CooperativeQaFireContext previous=cooperativeQaWeaponContext;
    cooperativeQaWeaponContext={event,candidate.matched?candidate.event:0,
        candidate.matched?cooperativeQaAttackTarget:0xffffffffu,now,candidate.matched?candidate.ageMs:0,
        weaponIndex,localWeapon?localProfile.pvpSeat:-1,localWeapon,ownerSides,ownerManager,ownerPlayer};
    int ammoBefore=weapon?~**(int**)(weapon+924):-1;
    // Retail 0x978A0 consumes six stack arguments (ret 0x18). Preserve all of
    // them: this observer is also reached by native firearm and NPC actions.
    char result=cooperativeQaOriginalWeaponAction(weapon,arg0,arg1,arg2,arg3,arg4,arg5);
    int ammoAfter=weapon?~**(int**)(weapon+924):-1;
    CooperativeQaFireContext actionContext=cooperativeQaWeaponContext;
    cooperativeQaWeaponContext=previous;
    DWORD parent=(cooperativeQaFireContext.eventId&&cooperativeQaFireContext.weaponIndex==weaponIndex)?
        cooperativeQaFireContext.eventId:0;
    DWORD inputEvent=actionContext.inputEventId,inputTarget=actionContext.inputTarget;
    DWORD fireInputEvent=parent?cooperativeQaFireContext.inputEventId:0;
    DWORD fireInputTarget=parent?cooperativeQaFireContext.inputTarget:0xffffffffu;
    if(localWeapon||parent){
        fprintf(logfile,"COOPQA event id=%lu type=weapon-action returnRva=%08lx weapon=%d localWeapon=%d result=%d ammoBefore=%d ammoAfter=%d parentFire=%lu parentFireInputEvent=%lu parentFireInputTarget=%lu parentCallScope=%s inputLink=%s inputEvent=%lu inputAgeMs=%lu inputTarget=%lu actionInputEvent=%lu actionInputAgeMs=%lu actionInputTarget=%lu thread=%lu tick=%lu ownerSideMask=%u ownerMember=%d weaponObject=%p observationReadOnly=1\n",
            event,returnRva,weaponIndex,localWeapon,result,ammoBefore,ammoAfter,parent,fireInputEvent,fireInputTarget,
            parent?"nested-call":"none",
            inputEvent?"near-time-candidate":"none",inputEvent,actionContext.inputAgeMs,inputTarget,
            actionContext.inputEventId,actionContext.inputAgeMs,actionContext.inputTarget,GetCurrentThreadId(),now,
            actionContext.ownerSides,actionContext.member,weapon);fflush(logfile);
    }
    return result;
}
static bool cooperativeQaShotWorldPosition(BYTE* node,float (&position)[3]) {
    if(!node)return false;float scratch[3]={};
    const float* world=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
    if(!world)return false;memcpy(position,world,sizeof(position));
    return reborn::cooperativeqa::finite({position[0],position[1],position[2]});
}
static void cooperativeQaObserveShotState(BYTE* projectile,const float* origin,const float* direction,DWORD event,DWORD now) {
    const CooperativeQaFireContext& action=cooperativeQaWeaponContext;
    if(!cooperativeQaNaturalPve||!action.eventId||!action.localActor||!action.ownerManager||!action.ownerPlayer)return;
    BYTE* body=*(BYTE**)(action.ownerPlayer+172),*node=body?*(BYTE**)(body+4):nullptr;
    float actorPosition[3]={},targetPosition[3]={};bool actorValid=cooperativeQaShotWorldPosition(node,actorPosition),targetValid=false;
    int targetHp=-1;DWORD selectedTarget=cooperativeQaNaturalLastInput.target;
    BYTE* pve=*(BYTE**)(action.ownerManager+24);BYTE** wrappers=pve?*(BYTE***)(pve+72):nullptr;
    DWORD count=pve?*(DWORD*)(pve+80):0;
    for(DWORD i=0;wrappers&&i<min(count,8192u);++i)if(wrappers[i]&&*(DWORD*)(wrappers[i]+88)==selectedTarget){
        BYTE* target=*(BYTE**)(wrappers[i]+20);
        if(target){targetHp=~**(int**)(target+136);targetValid=cooperativeQaShotWorldPosition(*(BYTE**)(target+4),targetPosition);}break;
    }
    // These are the original initializer's arguments and live world getters in
    // its parent action. They are observations, not a hit or collision verdict.
    fprintf(logfile,"COOPQA shot-state seat=%d event=%lu parentAction=%lu ownerSideMask=%u ownerMember=%d projectileObject=%p selectedTarget=%lu targetHp=%d targetPosValid=%d targetPosition=%.6f,%.6f,%.6f actorHp=%d actorPosValid=%d actorPosition=%.6f,%.6f,%.6f actorYaw=%.6f actorPitch=%.6f entryOrigin=%.6f,%.6f,%.6f entryDirection=%.6f,%.6f,%.6f nativeClock=%.6f tick=%lu callScope=nested-native-initializer readOnly=1\n",
        localProfile.pvpSeat,event,action.eventId,action.ownerSides,action.member,projectile,selectedTarget,targetHp,targetValid,
        targetPosition[0],targetPosition[1],targetPosition[2],body?~**(int**)(body+132):-1,actorValid,
        actorPosition[0],actorPosition[1],actorPosition[2],*(float*)(action.ownerPlayer+296),*(float*)(action.ownerPlayer+292),
        origin[0],origin[1],origin[2],direction[0],direction[1],direction[2],*(float*)(action.ownerManager+396),now);
}
static int __fastcall cooperativeQaBullet(BYTE* projectile,void*,float* origin,float* direction,int tick) {
    DWORD now=GetTickCount(),event=cooperativeQaNextTraceEvent(),parent=cooperativeQaFireContext.eventId;
    reborn::cooperativetrace::AttackCandidate candidate=reborn::cooperativetrace::recentAttackCandidate(
        cooperativeQaAttackInput,cooperativeQaNaturalPve,now,2500);
    DWORD returnRva=(DWORD)((BYTE*)_ReturnAddress()-(BYTE*)battleCore);
    cooperativeQaObserveShotState(projectile,origin,direction,event,now);
    int result=cooperativeQaOriginalBullet(projectile,origin,direction,tick);
    fprintf(logfile,"COOPQA bullet trace event=%lu returnRva=%08lx parentFire=%lu parentWeapon=%d parentInputEvent=%lu parentInputTarget=%lu attackLink=%s inputEvent=%lu inputAgeMs=%lu inputTarget=%lu inputWeapon=%d result=%d origin=%.3f,%.3f,%.3f direction=%.3f,%.3f,%.3f parentAction=%lu actionWeapon=%d actionLocal=%d actionInputEvent=%lu actionInputAgeMs=%lu actionInputTarget=%lu actionLink=%s thread=%lu tick=%d\n",
        event,returnRva,parent,cooperativeQaFireContext.weaponIndex,cooperativeQaFireContext.inputEventId,
        cooperativeQaFireContext.inputTarget,
        candidate.matched?"same-thread-near-time-candidate":"none",
        candidate.matched?candidate.event:0,candidate.matched?candidate.ageMs:0,
        candidate.matched?cooperativeQaAttackTarget:0xffffffffu,cooperativeQaAttackWeapon,
        result,origin[0],origin[1],origin[2],direction[0],direction[1],direction[2],
        cooperativeQaWeaponContext.eventId,cooperativeQaWeaponContext.weaponIndex,cooperativeQaWeaponContext.localActor,
        cooperativeQaWeaponContext.inputEventId,cooperativeQaWeaponContext.inputAgeMs,
        cooperativeQaWeaponContext.inputTarget,cooperativeQaWeaponContext.eventId?"nested-call":"none",
        GetCurrentThreadId(),tick);
    return result;
}
static void __fastcall cooperativeQaDamage(BYTE* unit,void*,void* source,unsigned damage,void* hit,void* direction,int kind,int shooter,int target,int percent,int flag1,int flag2,int element,int power,int flag3) {
    BYTE* manager=*(BYTE**)(unit+124),*wrapper=*(BYTE**)(unit+128);int before=~**(int**)(unit+136);
    DWORD now=GetTickCount(),event=cooperativeQaNextTraceEvent();
    DWORD returnRva=(DWORD)((BYTE*)_ReturnAddress()-(BYTE*)battleCore);
    DWORD victim=wrapper?*(DWORD*)(wrapper+88):0xffffffffu;
    DWORD parent=(cooperativeQaFireContext.eventId&&cooperativeQaFireContext.weaponIndex==20)?
        cooperativeQaFireContext.eventId:0;
    reborn::cooperativetrace::AttackCandidate candidate=reborn::cooperativetrace::recentAttackCandidate(
        cooperativeQaAttackInput,cooperativeQaNaturalPve,now,2500);
    cooperativeQaOriginalDamage(unit,source,damage,hit,direction,kind,shooter,target,percent,flag1,flag2,element,power,flag3);
    int after=~**(int**)(unit+136);
    fprintf(logfile,"COOPQA damage trace event=%lu returnRva=%08lx side=%d id=%lu targetArg=%d shooter=%d kind=%d damage=%u before=%d after=%d parentAction=%lu actionWeapon=%d actionLocal=%d actionInputEvent=%lu actionLink=%s thread=%lu tick=%lu\n",
        event,returnRva,manager==cooperativeQaAuthority?1:manager==cooperativeQaVisible?0:-1,
        victim,target,shooter,kind,damage,before,after,cooperativeQaWeaponContext.eventId,cooperativeQaWeaponContext.weaponIndex,
        cooperativeQaWeaponContext.localActor,cooperativeQaWeaponContext.inputEventId,
        cooperativeQaWeaponContext.eventId?"nested-call":"none",GetCurrentThreadId(),now);
    DWORD localFireAge=now-cooperativeQaLastLocalFire.startedAt;
    bool recentLocalFire=cooperativeQaLastLocalFire.eventId&&cooperativeQaLastLocalFire.inputEventId&&
        cooperativeQaLastLocalFire.weaponIndex==20&&localFireAge<=2500;
    if(cooperativeQaNaturalPve&&(parent||recentLocalFire||candidate.matched)){
        DWORD linkedFire=parent?parent:recentLocalFire?cooperativeQaLastLocalFire.eventId:0;
        DWORD inputEvent=parent?cooperativeQaFireContext.inputEventId:
            candidate.matched?candidate.event:cooperativeQaLastLocalFire.inputEventId;
        DWORD inputTarget=parent?cooperativeQaFireContext.inputTarget:
            candidate.matched?cooperativeQaAttackTarget:cooperativeQaLastLocalFire.inputTarget;
        DWORD inputAge=parent?cooperativeQaFireContext.inputAgeMs:
            candidate.matched?candidate.ageMs:cooperativeQaLastLocalFire.inputAgeMs+localFireAge;
        bool targetMatch=inputTarget!=0xffffffffu&&inputTarget==victim;
        const char* inputLink=parent?"call-scope-candidate":
            candidate.matched?(targetMatch?"same-thread-window-same-target-candidate":"same-thread-window-unmatched-target-candidate"):
            targetMatch?"same-seat-window-same-target-candidate":"same-seat-window-unmatched-target";
        fprintf(logfile,"COOPQA event id=%lu type=damage-candidate returnRva=%08lx fireEvent=%lu fireLink=%s inputLink=%s inputEvent=%lu inputAgeMs=%lu inputTarget=%lu attackWeapon=%d targetId=%lu targetArg=%d shooter=%d damage=%u before=%d after=%d sameTarget=%d thread=%lu tick=%lu\n",
            event,returnRva,linkedFire,parent?"call-scope-candidate":recentLocalFire?"same-seat-melee-candidate":"none",
            inputLink,inputEvent,inputAge,inputTarget,
            cooperativeQaAttackWeapon,victim,target,shooter,damage,before,after,targetMatch,GetCurrentThreadId(),now);
    }
    fflush(logfile);
    if(manager==cooperativeQaAuthority && before>after && element!=127)
        splashPveQaAssistance(manager,victim,shooter,[&](BYTE* other,DWORD id,unsigned amount){
            cooperativeQaOriginalDamage(other,source,amount,hit,direction,kind,shooter,(int)id,percent,flag1,flag2,element,power,flag3);
        });
}
static void* cooperativeQaObserve(DWORD offset,void* observer,const BYTE* expected,int size) {
    BYTE* target=battleCore+offset;if(memcmp(target,expected,size))return nullptr;
    BYTE* stub=(BYTE*)VirtualAlloc(nullptr,size+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);if(!stub)return nullptr;
    memcpy(stub,target,size);stub[size]=0xe9;*(DWORD*)(stub+size+1)=(DWORD)((target+size)-(stub+size+5));
    redirectBattleCall(target,observer);return stub;
}
static bool cooperativeQaInstall(BYTE* gm,BYTE* authority) {
    if(!cooperativeQaEnabled())return true;cooperativeQaVisible=gm;cooperativeQaAuthority=authority;
    char natural[32]={};unsigned naturalSeconds=0;
    if(localProfile.scene==0&&GetEnvironmentVariableA("REBORN_COOPERATIVE_NATURAL_PVE",natural,sizeof(natural))&&
       sscanf_s(natural,"%u",&naturalSeconds)==1&&naturalSeconds>=30&&naturalSeconds<=3600){
        char rangeSetting[32]={},rangeSuffix=0;float range=36.f;
        DWORD rangeLength=GetEnvironmentVariableA("REBORN_COOPERATIVE_FIREARM_RANGE",rangeSetting,sizeof(rangeSetting));
        if(rangeLength&&(rangeLength>=sizeof(rangeSetting)||sscanf_s(rangeSetting,"%f %c",&range,&rangeSuffix,1u)!=1||
                         !reborn::cooperativeqa::validNaturalFirearmRange(range)))return false;
        cooperativeQaNaturalFirearmRange=range;
        char healthRoute[32]={};
        DWORD healthRouteLength=GetEnvironmentVariableA("REBORN_COOPERATIVE_HEALTH_ROUTE",healthRoute,sizeof(healthRoute));
        if(healthRouteLength&&(healthRouteLength>=sizeof(healthRoute)||
            (strcmp(healthRoute,"routed")&&strcmp(healthRoute,"same-layer"))))return false;
        cooperativeQaNaturalRoutedHealth=strcmp(healthRoute,"same-layer")!=0;
        fprintf(logfile,"COOPQA health-route-policy mode=%s crossLayerRequiresGraph=1 inputOnly=1\n",
            cooperativeQaNaturalRoutedHealth?"routed":"same-layer");fflush(logfile);
        char ammoRoute[32]={};
        DWORD ammoRouteLength=GetEnvironmentVariableA("REBORN_COOPERATIVE_AMMO_ROUTE",ammoRoute,sizeof(ammoRoute));
        if(ammoRouteLength&&(ammoRouteLength>=sizeof(ammoRoute)||
            (strcmp(ammoRoute,"routed")&&strcmp(ammoRoute,"same-layer"))))return false;
        cooperativeQaNaturalRoutedAmmo=strcmp(ammoRoute,"routed")==0;
        fprintf(logfile,"COOPQA ammo-route-policy mode=%s crossLayerRequiresGraph=1 inputOnly=1\n",
            cooperativeQaNaturalRoutedAmmo?"routed":"same-layer");fflush(logfile);
        char targetPolicy[32]={};
        DWORD targetPolicyLength=GetEnvironmentVariableA("REBORN_COOPERATIVE_TARGET_POLICY",targetPolicy,sizeof(targetPolicy));
        if(targetPolicyLength&&(targetPolicyLength>=sizeof(targetPolicy)||
            (strcmp(targetPolicy,"current")&&strcmp(targetPolicy,"tower-threat"))))return false;
        cooperativeQaNaturalTowerThreatPolicy=strcmp(targetPolicy,"tower-threat")==0;
        fprintf(logfile,"COOPQA target-priority-policy mode=%s towerRadius=12 playerRange=36 sameLayerMetres=3 clearLineOnly=1 inputOnly=1\n",
            cooperativeQaNaturalTowerThreatPolicy?"tower-threat":"current");fflush(logfile);
        if(!cooperativeQaLoadStaticGeometry()||!cooperativeQaLoadNavigation())return false;
        cooperativeQaNaturalPve=true;cooperativeQaNaturalStarted=true;cooperativeQaNaturalStart=GetTickCount();
        char depotClose[32]={};
        GetEnvironmentVariableA("REBORN_COOPERATIVE_DEPOT_CLOSE",depotClose,sizeof(depotClose));
        cooperativeQaNaturalDepotNativeOnly=strcmp(depotClose,"legacy")!=0;
        const BYTE depotCloseSignature[]={0xe8,0x2b,0xff,0xff,0xff,0x84,0xc0};
        if(memcmp(battleCore+0x4a2a0,depotCloseSignature,sizeof(depotCloseSignature)))return false;
        fprintf(logfile,"COOPQA depot-policy nativeOnly=%d closeRva=4A2A0 gameplayWrites=0 inputOnly=1\n",
            cooperativeQaNaturalDepotNativeOnly);fflush(logfile);
        char evasion[32]={};GetEnvironmentVariableA("REBORN_COOPERATIVE_EVASION",evasion,sizeof(evasion));
        if(!strcmp(evasion,"probe"))cooperativeQaEvasionMode=CooperativeQaEvasionMode::Probe;
        else if(!strcmp(evasion,"probe-off"))cooperativeQaEvasionMode=CooperativeQaEvasionMode::ProbeOff;
        else if(!strcmp(evasion,"auto"))cooperativeQaEvasionMode=CooperativeQaEvasionMode::Auto;
        else if(!strcmp(evasion,"auto-off"))cooperativeQaEvasionMode=CooperativeQaEvasionMode::AutoOff;
        if(cooperativeQaEvasionAutomatic())cooperativeQaEvasionStage=CooperativeQaEvasionStage::Done;
        char triggerWindow[32]={};float triggerSeconds=0;
        if(cooperativeQaEvasionAutomatic()&&GetEnvironmentVariableA("REBORN_COOPERATIVE_EVASION_TRIGGER_SECONDS",triggerWindow,sizeof(triggerWindow))&&
           sscanf_s(triggerWindow,"%f",&triggerSeconds)==1&&triggerSeconds>0&&triggerSeconds<=3600)
            cooperativeQaEvasionAutoTriggerUntilClock=*(float*)(gm+396)+triggerSeconds;
        fprintf(logfile,"COOPQA evade-policy mode=%s scanCode=18 cycles=4 minKeyboardSamples=2 nativeClockTiming=1 keyboardProgressOnly=1 positionWrites=0 inputOnly=1\n",evasion[0]?evasion:"off");
        if(cooperativeQaEvasionAutomatic())fprintf(logfile,"COOPQA automatic-policy enabled=%d triggerNativeSeconds=%.3f triggerUntilClock=%.3f moveSeconds=0.4 cooldownSeconds=6.0 corridorMetres=8 faultLimit=2 clockWrites=0 inputOnly=1\n",
            cooperativeQaEvasionMode==CooperativeQaEvasionMode::Auto,triggerSeconds,cooperativeQaEvasionAutoTriggerUntilClock);
        fprintf(logfile,"COOPQA natural policy scene=0 limitMs=%lu firearmRange=%.3f input-only=%d position-writes=0 hp-writes=%d clock-writes=0 xp-writes=0 outcome-fixture=0\n",
            naturalSeconds*1000,cooperativeQaNaturalFirearmRange,!pveQaAssistanceEnabled,pveQaAssistanceEnabled);fflush(logfile);
    }
    const BYTE fire[]={0x83,0xec,0x18,0x57,0x8b,0xf9},bullet[]={0x8b,0x44,0x24,0x08,0x56,0x8b,0xf1};
    BYTE damage[]={0x6a,0xff,0x68,0,0,0,0};*(DWORD*)(damage+3)=(DWORD)(battleCore+0x105d38);
    const BYTE weaponActionSignature[]={0x55,0x8b,0xec,0x83,0xe4,0xf8,0x81,0xec,0x9c,0x01,0x00,0x00};
    const BYTE pickupApplySignature[]={0x8b,0x44,0x24,0x04,0x85,0xc0};
    const BYTE pickupKindApplySignature[]={0x55,0x8b,0xec,0x83,0xe4,0xf8};
    const BYTE inputQuerySignature[]={0x8b,0x44,0x24,0x04,0x3b,0x41,0x10};
    BYTE specialDispatchSignature[]={0x6a,0xff,0x68,0,0,0,0};*(DWORD*)(specialDispatchSignature+3)=(DWORD)(battleCore+0x1195eb);
    BYTE specialAuthoritySignature[]={0x6a,0xff,0x68,0,0,0,0};*(DWORD*)(specialAuthoritySignature+3)=(DWORD)(battleCore+0x114c3b);
    BYTE specialVisibleSignature[]={0x6a,0xff,0x68,0,0,0,0};*(DWORD*)(specialVisibleSignature+3)=(DWORD)(battleCore+0x118688);
    const BYTE specialStateSignature[]={0x81,0xec,0x9c,0x01,0x00,0x00};
    if(cooperativeQaNaturalPve){
        cooperativeQaOriginalInputQuery=(CooperativeQaNativeInputQuery)cooperativeQaObserve(0xe2c80,(void*)cooperativeQaEvasionInputQuery,inputQuerySignature,sizeof(inputQuerySignature));
        cooperativeQaOriginalSpecialDispatch=(CooperativeQaNativeSpecialDispatch)cooperativeQaObserve(0xe32f0,(void*)cooperativeQaSpecialDispatch,specialDispatchSignature,sizeof(specialDispatchSignature));
        cooperativeQaOriginalSpecialAuthority=(CooperativeQaNativeSpecialAction)cooperativeQaObserve(0xb70f0,(void*)cooperativeQaSpecialAuthority,specialAuthoritySignature,sizeof(specialAuthoritySignature));
        cooperativeQaOriginalSpecialVisible=(CooperativeQaNativeSpecialAction)cooperativeQaObserve(0xd4b90,(void*)cooperativeQaSpecialVisible,specialVisibleSignature,sizeof(specialVisibleSignature));
        cooperativeQaOriginalSpecialState=(CooperativeQaNativeSpecialState)cooperativeQaObserve(0x24070,(void*)cooperativeQaSpecialState,specialStateSignature,sizeof(specialStateSignature));
        fprintf(logfile,"COOPQA special-observers query=%d dispatch=%d authority=%d visible=%d state=%d queryControl=9 queryRva=E2C80 queryReturnBytes=1 retainedEax=1 actionStackBytes=12 stateStackBytes=4 readOnly=1\n",
            cooperativeQaOriginalInputQuery!=nullptr,cooperativeQaOriginalSpecialDispatch!=nullptr,
            cooperativeQaOriginalSpecialAuthority!=nullptr,cooperativeQaOriginalSpecialVisible!=nullptr,
            cooperativeQaOriginalSpecialState!=nullptr);fflush(logfile);
    }
    cooperativeQaOriginalFire=(decltype(cooperativeQaOriginalFire))cooperativeQaObserve(0x22750,(void*)cooperativeQaFire,fire,sizeof(fire));
    cooperativeQaOriginalBullet=(decltype(cooperativeQaOriginalBullet))cooperativeQaObserve(0x612a0,(void*)cooperativeQaBullet,bullet,sizeof(bullet));
    cooperativeQaOriginalDamage=(CooperativeQaDamage)cooperativeQaObserve(0x3e870,(void*)cooperativeQaDamage,damage,sizeof(damage));
    cooperativeQaOriginalWeaponAction=(CooperativeQaWeaponAction)
        cooperativeQaObserve(0x978a0,(void*)cooperativeQaWeaponAction,weaponActionSignature,sizeof(weaponActionSignature));
    cooperativeQaOriginalPickupApply=(CooperativeQaPickupApply)
        cooperativeQaObserve(0x2ceb0,(void*)cooperativeQaPickupApply,pickupApplySignature,sizeof(pickupApplySignature));
    cooperativeQaOriginalPickupKindApply=(CooperativeQaPickupKindApply)
        cooperativeQaObserve(0x2bb20,(void*)cooperativeQaPickupKindApply,pickupKindApplySignature,sizeof(pickupKindApplySignature));
    bool passed=cooperativeQaOriginalFire && cooperativeQaOriginalBullet && cooperativeQaOriginalDamage &&
        cooperativeQaOriginalWeaponAction && cooperativeQaOriginalPickupApply && cooperativeQaOriginalPickupKindApply;
    if(cooperativeQaNaturalPve)passed=passed&&cooperativeQaOriginalInputQuery&&cooperativeQaOriginalSpecialDispatch&&
        cooperativeQaOriginalSpecialAuthority&&cooperativeQaOriginalSpecialVisible&&cooperativeQaOriginalSpecialState;
    BYTE* player=*(BYTE**)(gm+28+localProfile.pvpSeat*4),*unit=player?*(BYTE**)(player+172):nullptr;
    BYTE* node=unit?*(BYTE**)(unit+4):nullptr;float scratch[3]={};
    if(node)memcpy(cooperativeQaSpawn,((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch),sizeof(cooperativeQaSpawn));
    BYTE* input=*(BYTE**)(battleSystem+28);
    for(int i=0;i<2;++i){
        BYTE* object=input?*(BYTE**)(input+(i?64:68)):nullptr;
        BYTE* device=object?*(BYTE**)(object+(i?32:60)):nullptr;
        void** clone=device?(void**)VirtualAlloc(nullptr,32*sizeof(void*),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE):nullptr;
        if(!clone){passed=false;continue;}
        cooperativeQaDevices[i]=device;cooperativeQaDeviceTables[i]=*(void***)device;cooperativeQaDeviceClones[i]=clone;
        memcpy(clone,cooperativeQaDeviceTables[i],32*sizeof(void*));clone[9]=(void*)cooperativeQaDeviceState;*(void***)device=clone;
    }
    passed=passed && node;
    fprintf(logfile,"COOPQA observers passed=%d fire=%d bullet=%d damage=%d weaponAction=%d stackArgumentBytes=24 pickupApply=%d pickupStackArgumentBytes=4 pickupKindApply=%d pickupKindStackArgumentBytes=4\n",
        passed,cooperativeQaOriginalFire!=nullptr,cooperativeQaOriginalBullet!=nullptr,
        cooperativeQaOriginalDamage!=nullptr,cooperativeQaOriginalWeaponAction!=nullptr,cooperativeQaOriginalPickupApply!=nullptr,
        cooperativeQaOriginalPickupKindApply!=nullptr);fflush(logfile);return passed;
}
static void cooperativeQaRestore() {
    if(cooperativeQaOriginalInputQuery){writeCode(battleCore+0xe2c80,(BYTE*)cooperativeQaOriginalInputQuery,7);VirtualFree((void*)cooperativeQaOriginalInputQuery,0,MEM_RELEASE);cooperativeQaOriginalInputQuery=nullptr;}
    if(cooperativeQaOriginalSpecialDispatch){writeCode(battleCore+0xe32f0,(BYTE*)cooperativeQaOriginalSpecialDispatch,7);VirtualFree((void*)cooperativeQaOriginalSpecialDispatch,0,MEM_RELEASE);cooperativeQaOriginalSpecialDispatch=nullptr;}
    if(cooperativeQaOriginalSpecialAuthority){writeCode(battleCore+0xb70f0,(BYTE*)cooperativeQaOriginalSpecialAuthority,7);VirtualFree((void*)cooperativeQaOriginalSpecialAuthority,0,MEM_RELEASE);cooperativeQaOriginalSpecialAuthority=nullptr;}
    if(cooperativeQaOriginalSpecialVisible){writeCode(battleCore+0xd4b90,(BYTE*)cooperativeQaOriginalSpecialVisible,7);VirtualFree((void*)cooperativeQaOriginalSpecialVisible,0,MEM_RELEASE);cooperativeQaOriginalSpecialVisible=nullptr;}
    if(cooperativeQaOriginalSpecialState){writeCode(battleCore+0x24070,(BYTE*)cooperativeQaOriginalSpecialState,6);VirtualFree((void*)cooperativeQaOriginalSpecialState,0,MEM_RELEASE);cooperativeQaOriginalSpecialState=nullptr;}
    for(int i=0;i<2;++i)if(cooperativeQaDevices[i]){
        *(void***)cooperativeQaDevices[i]=cooperativeQaDeviceTables[i];cooperativeQaDevices[i]=nullptr;
        VirtualFree(cooperativeQaDeviceClones[i],0,MEM_RELEASE);cooperativeQaDeviceClones[i]=nullptr;
    }
    if(cooperativeQaOriginalFire){writeCode(battleCore+0x22750,(BYTE*)cooperativeQaOriginalFire,6);VirtualFree((void*)cooperativeQaOriginalFire,0,MEM_RELEASE);cooperativeQaOriginalFire=nullptr;}
    if(cooperativeQaOriginalBullet){writeCode(battleCore+0x612a0,(BYTE*)cooperativeQaOriginalBullet,7);VirtualFree((void*)cooperativeQaOriginalBullet,0,MEM_RELEASE);cooperativeQaOriginalBullet=nullptr;}
    if(cooperativeQaOriginalDamage){writeCode(battleCore+0x3e870,(BYTE*)cooperativeQaOriginalDamage,7);VirtualFree((void*)cooperativeQaOriginalDamage,0,MEM_RELEASE);cooperativeQaOriginalDamage=nullptr;}
    if(cooperativeQaOriginalWeaponAction){writeCode(battleCore+0x978a0,(BYTE*)cooperativeQaOriginalWeaponAction,12);VirtualFree((void*)cooperativeQaOriginalWeaponAction,0,MEM_RELEASE);cooperativeQaOriginalWeaponAction=nullptr;}
    if(cooperativeQaOriginalPickupApply){writeCode(battleCore+0x2ceb0,(BYTE*)cooperativeQaOriginalPickupApply,6);VirtualFree((void*)cooperativeQaOriginalPickupApply,0,MEM_RELEASE);cooperativeQaOriginalPickupApply=nullptr;}
    if(cooperativeQaOriginalPickupKindApply){writeCode(battleCore+0x2bb20,(BYTE*)cooperativeQaOriginalPickupKindApply,6);VirtualFree((void*)cooperativeQaOriginalPickupKindApply,0,MEM_RELEASE);cooperativeQaOriginalPickupKindApply=nullptr;}
}
static void cooperativeQaLogNpcTowerProximity(BYTE* manager,int seat,int side,DWORD now) {
    if(!manager)return;BYTE* pve=*(BYTE**)(manager+24);if(!pve)return;
    BYTE** objectives=*(BYTE***)(pve+92);DWORD objectiveCount=*(DWORD*)(pve+100);
    reborn::cooperativeqa::Point towerPoints[32]={};LONG towerHealth[32]={};bool towerValid[32]={};
    for(DWORD i=0;objectives&&i<min(objectiveCount,_countof(towerPoints));++i){
        BYTE* wrapper=objectives[i],*tower=wrapper?*(BYTE**)(wrapper+20):nullptr;
        if(!tower||(*(BYTE***)tower)[108/4]!=battleCore+0x5da10)continue;
        float scratch[3]={};float* position=((float* (__thiscall*)(void*,void*))(*(void***)tower)[108/4])(tower,scratch);
        if(position&&reborn::cooperativeqa::finite({position[0],position[1],position[2]})){
            towerPoints[i]={position[0],position[1],position[2]};towerHealth[i]=*(LONG*)(tower+520);towerValid[i]=true;
        }
    }
    BYTE** npcs=*(BYTE***)(pve+72);DWORD npcCount=*(DWORD*)(pve+80);
    for(DWORD i=0;npcs&&i<min(npcCount,8192u);++i){
        BYTE* wrapper=npcs[i],*unit=wrapper?*(BYTE**)(wrapper+20):nullptr;
        if(!unit||~**(int**)(unit+136)<=0)continue;
        BYTE* node=*(BYTE**)(unit+4);if(!node)continue;
        float scratch[3]={};float* position=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
        if(!position||!reborn::cooperativeqa::finite({position[0],position[1],position[2]}))continue;
        float nearestTower=1.0e30f;int nearestTowerIndex=-1;
        for(DWORD tower=0;tower<objectiveCount&&tower<_countof(towerPoints);++tower)if(towerValid[tower]){
            float dx=position[0]-towerPoints[tower].x,dz=position[2]-towerPoints[tower].z;
            float distance=sqrtf(dx*dx+dz*dz);
            if(distance<nearestTower){nearestTower=distance;nearestTowerIndex=(int)tower;}
        }
        if(nearestTowerIndex<0||nearestTower>30.f)continue;
        float nearestPlayer=1.0e30f;int nearestMember=-1;
        for(int member=0;member<reborn::maxPvpPlayers;++member){
            BYTE* player=*(BYTE**)(manager+28+member*4);BYTE* body=player?*(BYTE**)(player+172):nullptr;
            BYTE* playerNode=body?*(BYTE**)(body+4):nullptr;if(!playerNode||~**(int**)(body+132)<=0)continue;
            float playerScratch[3]={};float* playerPosition=((float* (__thiscall*)(void*,void*))(*(void***)playerNode)[108/4])(playerNode,playerScratch);
            if(!playerPosition||!reborn::cooperativeqa::finite({playerPosition[0],playerPosition[1],playerPosition[2]}))continue;
            float dx=position[0]-playerPosition[0],dz=position[2]-playerPosition[2];float distance=sqrtf(dx*dx+dz*dz);
            if(distance<nearestPlayer){nearestPlayer=distance;nearestMember=member;}
        }
        fprintf(logfile,"COOPQA npc-proximity seat=%d side=%d id=%lu hp=%d position=%.3f,%.3f,%.3f nearestTower=%d towerHp=%ld towerDistanceXZ=%.3f nearestPlayer=%d playerDistanceXZ=%.3f tick=%lu readOnly=1\n",
            seat,side,*(DWORD*)(wrapper+88),~**(int**)(unit+136),position[0],position[1],position[2],
            nearestTowerIndex,towerHealth[nearestTowerIndex],nearestTower,nearestMember,nearestPlayer,now);
    }
}
static void cooperativeQaTick(BYTE* gm,BYTE* authority) {
    cooperativeQaEvasionSample(gm,GetTickCount());
    if(!cooperativeQaEnabled() || !gm || !authority)return;
    static DWORD sampleAt=0;DWORD now=GetTickCount();int seat=localProfile.pvpSeat;
    LONG action=InterlockedExchange(&cooperativeQaAction,0),value=cooperativeQaValue;
    static DWORD resultPanelAt=0;static bool resultCaptured=false;
    if(nativeMatchEnded && *(int*)(battleSystem+780)==8){
        if(!resultPanelAt)resultPanelAt=now;
        if(!resultCaptured && now-resultPanelAt>=3000){
            resultCaptured=true;
            fprintf(logfile,"COOPQA capture seat=%d label=1 passed=%d stable_ms=%lu\n",seat,qaPvPCapture("result"),now-resultPanelAt);fflush(logfile);
        }
    }
    if(action){fprintf(logfile,"COOPQA action begin id=%ld value=%ld\n",action,value);fflush(logfile);}
    if(action==2 && pvpTransport.isAuthority() && !nativeMatchEnded) {
        // Explicit duration/outcome fixture through the retail terminal command.
        // This is not a natural victory or a naturally played full round.
        BYTE* ui=*(BYTE**)(battleSystem+3728),*timer=ui?*(BYTE**)(ui+52):nullptr;
        if(timer)*(float*)(timer+208)=301.0f;
        for(int i=0;i<reborn::maxPvpPlayers;++i)if(localProfile.pvpMask&(1u<<i))*(float*)(battleSystem+5076+i*4)=301.0f;
        alignas(4) BYTE command[24]={};*(BYTE**)command=battleCore+0x134c70;
        *(WORD*)(command+4)=2006;*(DWORD*)(command+8)=0xffffffff;command[16]=(BYTE)(value?1:0);command[17]=1;
        *(DWORD*)(authority+512)=value?1:0;
        localAuthorityBroadcast(nullptr,nullptr,command,nullptr);
        fprintf(logfile,"COOPQA outcome fixture=%ld seat=%d\n",value,seat);
    }
    if(action==3 && !nativeMatchEnded) {
        BYTE* player=*(BYTE**)(gm+28+seat*4);
        BYTE* unit=*(BYTE**)(player+172),*node=*(BYTE**)(unit+4);float scratch[3]={},position[3]={};
        float* current=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
        memcpy(position,current,sizeof(position));position[2]+=(float)value;
        ((int (__thiscall*)(void*,void*,int))(battleCore+0x264e0))(player,position,0);
        alignas(4) BYTE command[160]={};((void* (__thiscall*)(void*))(battleCore+0xb53b0))(command);
        command[16]=(BYTE)seat;*(int*)(command+12)=(int)(*(float*)(gm+396)*1000);memcpy(command+20,position,sizeof(position));
        if(pvpTransport.isAuthority())((void (__thiscall*)(void*,void*,int,int))(battleCore+0xb6e10))(*(BYTE**)(battleSystem+3148),command,0,0);
        localPlayerSend(nullptr,nullptr,command);fprintf(logfile,"COOPQA movement fixture seat=%d z=%ld\n",seat,value);
    }
    if(action==4)fprintf(logfile,"COOPQA capture seat=%d label=%ld passed=%d\n",seat,value,qaPvPCapture(value?"result":"combat"));
    if(action==9 && !nativeMatchEnded)cooperativeQaWalkUntil=now+900;
    if(action==10 && !nativeMatchEnded){
        BYTE* player=*(BYTE**)(gm+28+seat*4);
        cooperativeQaCameraTarget=1-player[394];cooperativeQaCameraStarted=0;cooperativeQaCameraUntil=now+8000;
    }
    if(action==11 && !nativeMatchEnded){
        BYTE* player=*(BYTE**)(gm+28+seat*4);
        ((int (__thiscall*)(void*,void*,int))(battleCore+0x264e0))(player,cooperativeQaSpawn,0);
        alignas(4) BYTE move[160]={};((void* (__thiscall*)(void*))(battleCore+0xb53b0))(move);
        move[16]=(BYTE)seat;*(int*)(move+12)=(int)(*(float*)(gm+396)*1000);memcpy(move+20,cooperativeQaSpawn,12);
        if(pvpTransport.isAuthority())((void (__thiscall*)(void*,void*,int,int))(battleCore+0xb6e10))(*(BYTE**)(battleSystem+3148),move,0,0);
        localPlayerSend(nullptr,nullptr,move);
        fprintf(logfile,"COOPQA spawn return fixture seat=%d position=%.3f,%.3f,%.3f\n",seat,cooperativeQaSpawn[0],cooperativeQaSpawn[1],cooperativeQaSpawn[2]);
    }
    if(action==8 && !nativeMatchEnded){
        BYTE* ui=*(BYTE**)(battleSystem+3728),*depot=ui?*(BYTE**)(ui+112):nullptr;
        if(depot && (depot[324] || depot[325]) && !((char (__thiscall*)(void*))(battleCore+0x4a1d0))(depot))
            ((void (__thiscall*)(void*))(battleCore+0x4a2a0))(depot);
        fprintf(logfile,"COOPQA native depot close seat=%d present=%d\n",seat,depot!=nullptr);fflush(logfile);
    }
    if(action==5 && pvpTransport.isAuthority() && value>=0 && value<reborn::maxPvpPlayers && !nativeMatchEnded){
        BYTE* player=*(BYTE**)(authority+28+value*4),*role=player?*(BYTE**)(player+56):nullptr;
        if(role)((void (__thiscall*)(void*,DWORD))(battleCore+0x2ce50))(player,*(DWORD*)(role+88)*(*(DWORD*)(role+84)+2));
        fprintf(logfile,"COOPQA damage XP fixture member=%ld\n",value);
    }
    if((action==6 || action==7) && !nativeMatchEnded){
        BYTE* pve=*(BYTE**)(gm+24);BYTE** npcs=pve?*(BYTE***)(pve+72):nullptr;BYTE* target=nullptr;
        for(DWORD i=0;npcs && i<*(DWORD*)(pve+80);++i)if(*(DWORD*)(npcs[i]+88)==(DWORD)value)target=npcs[i];
        BYTE* npc=target?*(BYTE**)(target+20):nullptr,*player=*(BYTE**)(gm+28+seat*4),*unit=player?*(BYTE**)(player+172):nullptr;
        if(npc && unit && ~**(int**)(npc+136)>0){
            float origin[3]={},destination[3]={},scratch[3]={};BYTE* node=*(BYTE**)(unit+4);
            memcpy(origin,((float* (__thiscall*)(void*,void*))(*(void***)node)[116/4])(node,scratch),sizeof(origin));node=*(BYTE**)(npc+4);
            memcpy(destination,((float* (__thiscall*)(void*,void*))(*(void***)node)[116/4])(node,scratch),sizeof(destination));
            if(action==7){
                float position[3]={destination[0],destination[1]+.2f,destination[2]-5};
                ((int (__thiscall*)(void*,void*,int))(battleCore+0x264e0))(player,position,0);
                alignas(4) BYTE move[160]={};((void* (__thiscall*)(void*))(battleCore+0xb53b0))(move);
                move[16]=(BYTE)seat;*(int*)(move+12)=(int)(*(float*)(gm+396)*1000);memcpy(move+20,position,sizeof(position));
                if(pvpTransport.isAuthority())((void (__thiscall*)(void*,void*,int,int))(battleCore+0xb6e10))(*(BYTE**)(battleSystem+3148),move,0,0);
                localPlayerSend(nullptr,nullptr,move);fprintf(logfile,"COOPQA proximity fixture seat=%d target=%ld position=%.3f,%.3f,%.3f\n",seat,value,position[0],position[1],position[2]);
            }else{
            origin[1]+=1.2f;destination[1]+=1.0f;
            float x=destination[0]-origin[0],y=destination[1]-origin[1],z=destination[2]-origin[2];
            float angles[3]={-atan2f(y,sqrtf(x*x+z*z))*57.2957795f,atan2f(x,z)*57.2957795f,0};
            alignas(4) BYTE command[160]={};((void* (__thiscall*)(void*))(battleCore+0xb5470))(command);
            *(BYTE**)command=battleCore+0x14653c;*(WORD*)(command+4)=2104;command[16]=(BYTE)seat;command[24]=0;
            int tick=(int)(*(float*)(gm+396)*1000);*(int*)(command+12)=tick;memcpy(command+52,origin,sizeof(origin));memcpy(command+64,angles,sizeof(angles));
            ((int (__thiscall*)(void*,int))(battleCore+0x2ecf0))(unit,0);
            char fired=((char (__thiscall*)(void*,void*,void*,int))(battleCore+0x22750))(player,command+52,command+64,tick);
            // Retail fire writes its output trajectory into these buffers.
            // Send the intended input, as the existing PvP native QA does.
            fprintf(logfile,"COOPQA fire buffers input=%.3f,%.3f,%.3f angles=%.3f,%.3f,%.3f output=%.3f,%.3f,%.3f angles=%.3f,%.3f,%.3f\n",origin[0],origin[1],origin[2],angles[0],angles[1],angles[2],*(float*)(command+52),*(float*)(command+56),*(float*)(command+60),*(float*)(command+64),*(float*)(command+68),*(float*)(command+72));
            memcpy(command+52,origin,sizeof(origin));memcpy(command+64,angles,sizeof(angles));
            if(pvpTransport.isAuthority())((void (__thiscall*)(void*,void*,int,int))(battleCore+0xb70f0))(*(BYTE**)(battleSystem+3148),command,0,0);
            localPlayerSend(nullptr,nullptr,command);fprintf(logfile,"COOPQA native fire seat=%d target=%ld fired=%d\n",seat,value,fired);
            }
        }
    }
    if(action==1 || now-sampleAt>=1000){
        sampleAt=now;
        fprintf(logfile,"COOPQA snapshot seat=%d scene=%d mask=%lu host=%u ended=%d saved=%d sent=%lu received=%lu state=%d\n",seat,localProfile.scene,localProfile.pvpMask,battleSystem[3132],nativeMatchEnded,matchResultSaved,pvpTransport.sent,pvpTransport.received,*(int*)(battleSystem+780));
        fprintf(logfile,"COOPQA transport recoveries=%lu\n",pvpTransport.recoveries());
        BYTE* local=*(BYTE**)(gm+28+seat*4);
        fprintf(logfile,"COOPQA input mouse=%lu keyboard=%lu firstPerson=%u walkActive=%d cameraActive=%d\n",cooperativeQaSamples[0],cooperativeQaSamples[1],local?local[394]:0,(LONG)(cooperativeQaWalkUntil-now)>0,(LONG)(cooperativeQaCameraUntil-now)>0);
        BYTE* ui=*(BYTE**)(battleSystem+3728),*depot=ui?*(BYTE**)(ui+112):nullptr;
        if(depot)fprintf(logfile,"COOPQA depot visible=%u,%u busy=%d reward_draw=%u,%u\n",depot[324],depot[325],((char (__thiscall*)(void*))(battleCore+0x4a1d0))(depot),battleCore[0x50083],battleCore[0x50092]);
        BYTE* panel=ui?*(BYTE**)(ui+144):nullptr;
        if(panel)fprintf(logfile,"COOPQA totals side=0 values=%ld,%ld,%ld reward_display=%ld,%ld\n",*(LONG*)(panel+0x36c),*(LONG*)(panel+0x370),*(LONG*)(panel+0x374),*(LONG*)(panel+0x388),*(LONG*)(panel+0x38c));
        for(int side=0;side<2;++side){BYTE* manager=side?authority:gm;BYTE* pve=*(BYTE**)(manager+24);
            fprintf(logfile,"COOPQA manager seat=%d side=%d local=%d host=%d outcome=%lu monsters=%lu\n",seat,side,*(int*)(manager+608),*(int*)(manager+604),*(DWORD*)(manager+512),pve?*(DWORD*)(pve+80):0);
            BYTE* config=pve?*(BYTE**)(pve+56):nullptr;
            fprintf(logfile,"COOPQA continuation side=%d clock=%.3f wave=%.3f remaining=%lu spawned=%lu ready=%u\n",side,*(float*)(manager+396),*(float*)(manager+404),config?*(DWORD*)(config+188):0,*(DWORD*)(battleCore+0x1994f8),manager[601]);
            for(int i=0;i<reborn::maxPvpPlayers;++i)if(BYTE* player=*(BYTE**)(manager+28+i*4)){
                BYTE* role=*(BYTE**)(player+56),*unit=*(BYTE**)(player+172),*node=unit?*(BYTE**)(unit+4):nullptr;float scratch[3]={};
                float* position=node?((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch):scratch;
                fprintf(logfile,"COOPQA player seat=%d side=%d member=%d id=%lu team=%d hp=%d level=%d xp=%d position=%.3f,%.3f,%.3f reward=%lu,%lu\n",seat,side,i,*(DWORD*)role,*(int*)(player+68),unit?~**(int**)(unit+132):-1,~**(int**)(role+76),~**(int**)(role+80),position[0],position[1],position[2],*(DWORD*)(role+128),*(DWORD*)(role+132));
                fprintf(logfile,"COOPQA counters side=%d member=%d values=%d,%d,%d,%.17g\n",side,i,~**(int**)(role+140),~**(int**)(role+144),~**(int**)(role+76),((double (__thiscall*)(void*))(battleCore+0x21330))(role+152));
                BYTE** equipped=*(BYTE***)(role+156);
                fprintf(logfile,"COOPQA tools side=%d member=%d slots=%lu equipped=%d,%d\n",side,i,*(DWORD*)(role+164),equipped[4]?*(int*)equipped[4]:-1,equipped[5]?*(int*)equipped[5]:-1);
            }
            BYTE** npcs=pve?*(BYTE***)(pve+72):nullptr;
            for(DWORD i=0;npcs && i<min(*(DWORD*)(pve+80),32u);++i){BYTE* npc=*(BYTE**)(npcs[i]+20);if(npc)fprintf(logfile,"COOPQA npc side=%d id=%lu hp=%d\n",side,*(DWORD*)(npcs[i]+88),~**(int**)(npc+136));}
            if(cooperativeQaNaturalPve)cooperativeQaLogNpcTowerProximity(manager,seat,side,now);
            BYTE** objectives=pve?*(BYTE***)(pve+92):nullptr;
            for(DWORD i=0;objectives&&i<min(*(DWORD*)(pve+100),32u);++i){
                BYTE* wrapper=objectives[i],*tower=wrapper?*(BYTE**)(wrapper+20):nullptr;
                // CTowerNode is itself the scene object (ctor 0x8C700).
                // Its +4 is a C++ virtual-base table, unlike playerUnit+4.
                // Accept only the independently verified world getter.
                float point[3]={};bool valid=false;
                if(tower&&(*(BYTE***)tower)[108/4]==battleCore+0x5da10){float scratch[3]={};
                    const float* coordinates=((float* (__thiscall*)(void*,void*))(*(void***)tower)[108/4])(tower,scratch);
                    if(coordinates){memcpy(point,coordinates,sizeof(point));valid=reborn::cooperativeqa::finite({point[0],point[1],point[2]});}}
                if(tower)fprintf(logfile,"COOPQA objective seat=%d side=%d index=%lu hp=%ld maximum=%ld position=%.3f,%.3f,%.3f positionValid=%d clock=%.3f tick=%lu readOnly=1\n",
                    seat,side,i,*(LONG*)(tower+520),*(LONG*)(tower+524),point[0],point[1],point[2],valid,*(float*)(manager+396),now);
            }
        }
        fflush(logfile);
    }
    if(action){fprintf(logfile,"COOPQA action complete id=%ld value=%ld\n",action,value);fflush(logfile);}
}
#endif
