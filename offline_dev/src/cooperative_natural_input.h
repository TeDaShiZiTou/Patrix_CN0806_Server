#pragma once
#include <cstddef>
#include <cmath>
#include <cstdint>

namespace reborn::cooperativeqa {
struct Point { float x=0,y=0,z=0; };
struct Target {
    std::uint32_t id=0; Point position{}; int health=0;
    bool staticOccluded=false,towerThreat=false;
};
struct TowerThreat { Point position{}; int health=0; };
struct Weapon { int ammo=0,reserve=0,index=-1; };
struct Pickup { std::uintptr_t id=0; Point position{}; int kind=-1; bool available=false; float cooldown=0; };
struct Input {
    int mouseX=0,mouseY=0;
    std::uint32_t target=0xffffffffu;
    Point targetPosition{};
    float distance=0,horizontalDistance=0,verticalDifference=0;
    float yawError=0,pitchError=0;
    bool valid=false,forward=false,backward=false,left=false,right=false;
    bool fire=false,reload=false,evade=false,recovery=false,resupply=false,healing=false,staticOccluded=false,navigating=false,groundClipped=false,towerThreat=false;
    Point waypoint{};
    std::uintptr_t pickup=0;
};
struct MovementRecovery {
    // Movement progress is measured from player position only; target motion is not progress.
    Point progressAnchor{};
    std::uint32_t lastProgressAt=0,recoveryStartedAt=0,recoveryUntil=0;
    std::uint32_t target=0xffffffffu;
    unsigned stalledAttempts=0;
    bool initialized=false,active=false,nextRight=true;
    bool targetTracked=false,targetPositionTracked=false;
    std::uintptr_t pickup=0;
};
struct WeaponSelectionState {
    int slot=-1,lastRequestedSlot=-1;
    std::uint32_t selectUntil=0,fireSuppressUntil=0,lastSelect=0;
};
inline bool tickBefore(std::uint32_t now,std::uint32_t deadline) {
    std::uint32_t remaining=deadline-now;return remaining!=0&&remaining<0x80000000u;
}
inline void suppressFireUntil(Input& input,std::uint32_t now,std::uint32_t deadline) {
    if(tickBefore(now,deadline))input.fire=false;
}
inline void clearWeaponSelectionPulse(WeaponSelectionState& state,std::uint32_t now) {
    state.slot=-1;state.lastRequestedSlot=-1;state.selectUntil=0;
    if(!tickBefore(now,state.fireSuppressUntil))state.fireSuppressUntil=0;
}
inline bool updateWeaponSelection(WeaponSelectionState& state,int wantedSlot,int activeSlot,
                                  std::uint32_t now) {
    if(wantedSlot<0){clearWeaponSelectionPulse(state,now);return false;}
    bool changed=state.slot!=wantedSlot;
    if(changed){state.slot=wantedSlot;state.selectUntil=0;}
    if(activeSlot==wantedSlot){state.selectUntil=0;return false;}
    if((std::uint32_t)(now-state.lastSelect)<500u)return false;
    bool newlyRequested=state.lastRequestedSlot!=wantedSlot;
    state.lastSelect=now;state.lastRequestedSlot=wantedSlot;state.selectUntil=now+150u;
    if(newlyRequested)state.fireSuppressUntil=now+500u;
    return true;
}
inline bool weaponSelectionPulseActive(const WeaponSelectionState& state,std::uint32_t now) {
    return tickBefore(now,state.selectUntil);
}
inline bool finite(Point p) { return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z); }
inline bool requiresVerticalCombatRoute(Point origin,Point goal,float sameLayerTolerance=3.0f) {
    return !finite(origin)||!finite(goal)||!std::isfinite(sameLayerTolerance)||sameLayerTolerance<=0||
        std::fabs(goal.y-origin.y)>=sameLayerTolerance;
}
inline float combatTargetLayerPriorityPenalty(Point origin,Point target,float sameLayerTolerance=3.0f) {
    return requiresVerticalCombatRoute(origin,target,sameLayerTolerance)?1.0e8f:0.0f;
}
inline bool allowUnroutedCombatApproach(Point origin,Point goal,bool routeFound,float sameLayerTolerance=3.0f) {
    if(!finite(origin)||!finite(goal))return false;
    return routeFound||!requiresVerticalCombatRoute(origin,goal,sameLayerTolerance);
}
inline float horizontalSquared(Point a,Point b) { float x=a.x-b.x,z=a.z-b.z;return x*x+z*z; }
inline float angleDifference(float wanted,float current) {
    float value=wanted-current;while(value>180)value-=360;while(value<-180)value+=360;return value;
}
inline int mouseDelta(float degrees,float scale) {
    if(!std::isfinite(degrees)||!std::isfinite(scale)||scale<=0)return 0;
    float raw=std::round(degrees/scale);if(raw>96)return 96;if(raw< -96)return -96;return (int)raw;
}
inline Input movementRecoverySample(Input input,std::uint32_t now,const MovementRecovery& state,bool melee=false) {
    input.left=!state.nextRight;input.right=state.nextRight;
    bool closeFirearmStall=!melee&&state.targetTracked&&input.target!=0xffffffffu&&
        input.backward&&!input.forward&&input.horizontalDistance<10.0f;
    if(melee&&state.targetTracked&&state.stalledAttempts>=3&&input.forward&&!input.backward){
        // Repeatedly alternating a short diagonal approach can leave melee actors
        // oscillating at the same collision boundary. Back off, clear it laterally,
        // then resume forward pressure through the native movement path.
        std::uint32_t elapsed=now-state.recoveryStartedAt;
        input.left=state.nextRight;input.right=!state.nextRight;
        if(elapsed<400u){input.forward=false;input.backward=true;input.left=false;input.right=false;}
        else if(elapsed<1000u){input.forward=false;input.backward=false;}
    }else if(closeFirearmStall&&state.stalledAttempts>=3){
        // A close-range firearm normally backs away. If repeated attempts make no
        // progress, clear the wall laterally before resuming a bounded approach.
        std::uint32_t elapsed=now-state.recoveryStartedAt;
        input.backward=false;input.left=!state.nextRight;input.right=state.nextRight;
        input.forward=elapsed>=400u;
    }else if(melee&&state.targetTracked&&input.forward&&!input.backward){
        // A melee player must still close through the native collision path.
        // Give the corner a short pure lateral pulse, then resume forward
        // pressure; do not spend the whole recovery window backing off or
        // idling before the two-metre retail attack range can be reached.
        std::uint32_t elapsed=now-state.recoveryStartedAt;
        if(elapsed<300u)input.forward=false;
    }else if(state.targetTracked&&state.stalledAttempts>=3&&input.forward&&!input.backward){
        // Repeated diagonal pressure can keep a player pinned against a corner.
        // Release it using only native movement samples before trying to approach again.
        std::uint32_t elapsed=now-state.recoveryStartedAt;
        if(elapsed<400u){input.forward=false;input.backward=true;input.left=false;input.right=false;}
        else if(elapsed<1400u){input.forward=false;input.backward=false;}
    }
    input.recovery=true;return input;
}
inline Input recoverStalledMovement(Input input,Point position,std::uint32_t now,MovementRecovery& state,
                                    bool melee=false,bool initialRight=true) {
    if(!input.valid||!finite(position)){state={};return input;}
    bool targetTracked=(input.target!=0xffffffffu||(input.resupply&&input.pickup!=0))&&
        std::isfinite(input.horizontalDistance);
    bool targetPositionTracked=targetTracked&&finite(input.targetPosition);
    if(!state.initialized){
        state={};state.nextRight=initialRight;state.initialized=true;state.progressAnchor=position;state.lastProgressAt=now;
        state.targetPositionTracked=targetPositionTracked;
        state.targetTracked=targetTracked;state.target=targetTracked?input.target:0xffffffffu;
        state.pickup=input.resupply?input.pickup:0;return input;
    }
    // A target change starts a new geometric comparison without granting a fresh
    // stall grace period. Keep the player's position as the origin of that comparison.
    bool targetChanged=targetTracked!=state.targetTracked||
        (targetTracked&&(input.target!=state.target||state.pickup!=(input.resupply?input.pickup:0)));
    if(targetChanged){
        state.progressAnchor=position;
        state.targetPositionTracked=targetPositionTracked;
    }
    state.targetTracked=targetTracked;state.target=targetTracked?input.target:0xffffffffu;
    state.pickup=input.resupply?input.pickup:0;
    bool madeProgress=false;
    bool evading=!melee&&!input.resupply&&!input.staticOccluded&&!input.navigating&&
        input.horizontalDistance<20.f&&!input.forward&&(input.backward||input.left||input.right);
    if(!targetChanged&&targetTracked&&targetPositionTracked&&state.targetPositionTracked&&!evading){
        // Compare both player positions against the same current target position.
        // This ignores NPC movement and rejects lateral oscillation that does not
        // materially shorten the player's horizontal approach distance.
        float anchorRange=std::sqrt(horizontalSquared(state.progressAnchor,input.targetPosition));
        float currentRange=std::sqrt(horizontalSquared(position,input.targetPosition));
        madeProgress=std::isfinite(anchorRange)&&std::isfinite(currentRange)&&
            anchorRange-currentRange>=0.4f;
    }else if(!targetChanged){
        // Clear firearm retreat and strafing deliberately preserve or increase
        // range. Actual player displacement is progress for those inputs; an
        // approaching enemy alone still cannot reset the stall timer.
        float moved=horizontalSquared(state.progressAnchor,position);
        madeProgress=std::isfinite(moved)&&moved>=0.16f;
    }
    if(madeProgress){
        state.progressAnchor=position;
        state.targetPositionTracked=targetPositionTracked;
        state.lastProgressAt=now;state.active=false;state.recoveryUntil=0;state.nextRight=true;state.stalledAttempts=0;input.recovery=false;return input;
    }
    bool requested=input.forward||input.backward||input.left||input.right;
    if(!requested){state.progressAnchor=position;state.lastProgressAt=now;state.active=false;state.recoveryUntil=0;state.nextRight=true;state.stalledAttempts=0;input.recovery=false;return input;}
    if(state.active){
        if(tickBefore(now,state.recoveryUntil)){
            return movementRecoverySample(input,now,state,melee);
        }
        state.active=false;state.lastProgressAt=now;
        ++state.stalledAttempts;
        if(melee||!state.targetTracked||state.stalledAttempts%3==0)state.nextRight=!state.nextRight;
        input.recovery=false;return input;
    }
    const std::uint32_t retryDelay=state.targetTracked?350u:2200u;
    if((std::uint32_t)(now-state.lastProgressAt)<retryDelay){input.recovery=false;return input;}
    state.active=true;state.recoveryStartedAt=now;
    bool closeFirearmStall=!melee&&state.targetTracked&&input.backward&&!input.forward&&
        input.horizontalDistance<10.0f;
    state.recoveryUntil=now+(state.targetTracked?
        (melee?(state.stalledAttempts>=3?2200u:900u):
         (state.stalledAttempts>=3&&closeFirearmStall?2200u:(state.stalledAttempts>=3?2600u:1200u))):650u);
    return movementRecoverySample(input,now,state,melee);
}
inline const Target* nearestTarget(Point origin,const Target* targets,std::size_t count) {
    if(!finite(origin)||!targets)return nullptr;const Target* best=nullptr;float score=1e30f;
    for(std::size_t i=0;i<count;++i){const Target& target=targets[i];if(target.health<=0||!finite(target.position))continue;
        float dy=origin.y-target.position.y;float d=horizontalSquared(origin,target.position)+2.0f*dy*dy;
        if(!std::isfinite(d))continue;if(d<score || (d==score && (!best||target.id<best->id))){score=d;best=&target;}
    }
    return best;
}
inline const Target* nearestCombatTarget(Point origin,const Target* targets,std::size_t count) {
    if(!finite(origin)||!targets)return nullptr;const Target* clear=nullptr;float score=1e30f;
    for(std::size_t i=0;i<count;++i){const Target& target=targets[i];
        if(target.staticOccluded||target.health<=0||!finite(target.position))continue;
        float dy=origin.y-target.position.y,d=horizontalSquared(origin,target.position)+2.0f*dy*dy;
        if(!std::isfinite(d))continue;
        if(d<score||(d==score&&(!clear||target.id<clear->id))){clear=&target;score=d;}
    }
    return clear?clear:nearestTarget(origin,targets,count);
}
inline const Target* nearestTowerThreat(Point origin,const Target* targets,std::size_t count,
                                        const TowerThreat* towers,std::size_t towerCount,
                                        float towerRadius,float playerRange) {
    if(!finite(origin)||!targets||!towers||!std::isfinite(towerRadius)||towerRadius<0||
       !std::isfinite(playerRange)||playerRange<0)return nullptr;
    const Target* best=nullptr;float bestTowerDistance=1e30f,bestPlayerDistance=1e30f;
    float towerRadiusSquared=towerRadius*towerRadius,playerRangeSquared=playerRange*playerRange;
    for(std::size_t i=0;i<count;++i){
        const Target& target=targets[i];
        if(target.staticOccluded||target.health<=0||!finite(target.position)||
           std::fabs(target.position.y-origin.y)>=3.0f)continue;
        float playerDistance=horizontalSquared(origin,target.position);
        if(!std::isfinite(playerDistance)||playerDistance>playerRangeSquared)continue;
        float nearestTowerDistance=1e30f;
        for(std::size_t j=0;j<towerCount;++j){
            if(towers[j].health<=0||!finite(towers[j].position))continue;
            float distance=horizontalSquared(target.position,towers[j].position);
            if(std::isfinite(distance)&&distance<nearestTowerDistance)nearestTowerDistance=distance;
        }
        if(nearestTowerDistance>towerRadiusSquared)continue;
        if(nearestTowerDistance<bestTowerDistance||
           (nearestTowerDistance==bestTowerDistance&&
            (playerDistance<bestPlayerDistance||
             (playerDistance==bestPlayerDistance&&(!best||target.id<best->id))))){
            best=&target;bestTowerDistance=nearestTowerDistance;bestPlayerDistance=playerDistance;
        }
    }
    return best;
}
inline bool firearmIndex(int index) {
    // Indexes are from shop_catalog.h slots 0/1 (primary/secondary firearms).
    // 15/16 are internal shotgun templates confirmed in local-completion-repair.
    return index==0 || index==1 || index==3 || index==5 || index==6 || index==9 ||
        index==11 || (index>=13 && index<=18) || index==21 || index==23 ||
        (index>=24 && index<=25) || (index>=28 && index<=35) ||
        (index>=38 && index<=69) || index==80 || (index>=83 && index<=97) ||
        (index>=107 && index<=111) || (index>=113 && index<=116) ||
        (index>=119 && index<=137) || (index>=141 && index<=142) ||
        (index>=144 && index<=161) || (index>=165 && index<=168) ||
        (index>=189 && index<=190) || (index>=192 && index<=199);
}
inline int chooseWeapon(const Weapon* weapons,std::size_t count) {
    if(!weapons)return -1;int chosen=-1;long long best=-1;
    for(std::size_t i=0;i<count;++i){const Weapon& weapon=weapons[i];
        if(weapon.ammo<0||weapon.reserve<0||!firearmIndex(weapon.index))continue;
        if(weapon.ammo==0&&weapon.reserve==0)continue;
        long long score=weapon.ammo>0?(1LL<<32)+weapon.ammo:weapon.reserve;
        if(score>best){best=score;chosen=(int)i;}
    }
    return chosen;
}
inline bool tacticalKnifeIndex(int index) { return index==20; }
inline bool usableFirearm(const Weapon& weapon) {
    return firearmIndex(weapon.index)&&weapon.ammo>=0&&weapon.reserve>=0&&
        (weapon.ammo>0||weapon.reserve>0);
}
// Retail 0x2BB20 restores ammunition for kinds 2, 8 and 17. Kinds 14/23
// take the player-effect branch at 0x2C54C and must not become ammo goals.
inline bool ammoPickupKind(int kind) { return kind==2||kind==8||kind==17; }
// Retail kind 0 enters 0x2BCBB and restores the unit health property at +0x84.
inline bool healthPickupKind(int kind) { return kind==0; }
inline bool activeSupplyPickup(const Pickup& pickup,bool healing) {
    return pickup.id&&(healing?healthPickupKind(pickup.kind):ammoPickupKind(pickup.kind))&&
        pickup.available&&std::isfinite(pickup.cooldown)&&pickup.cooldown<=0&&finite(pickup.position);
}
inline const Pickup* nearestSupplyPickup(Point origin,const Pickup* pickups,std::size_t count,bool healing) {
    if(!finite(origin)||!pickups)return nullptr;
    const Pickup* best=nullptr;float score=1e30f;
    for(std::size_t i=0;i<count;++i){const Pickup& pickup=pickups[i];
        if(!activeSupplyPickup(pickup,healing)||std::fabs(pickup.position.y-origin.y)>=3.0f)continue;
        float distance=horizontalSquared(origin,pickup.position);
        if(std::isfinite(distance)&&(distance<score||(distance==score&&(!best||pickup.id<best->id)))){
            score=distance;best=&pickup;
        }
    }
    return best;
}
inline const Pickup* nearestAmmoPickup(Point origin,const Pickup* pickups,std::size_t count) {
    return nearestSupplyPickup(origin,pickups,count,false);
}
inline const Pickup* nearestHealthPickup(Point origin,const Pickup* pickups,std::size_t count) {
    return nearestSupplyPickup(origin,pickups,count,true);
}
inline const Pickup* nearestNativeSupplyPickup(Point origin,const Pickup* pickups,std::size_t count,bool healing) {
    const Pickup* closest=nearestSupplyPickup(origin,pickups,count,healing);
    if(!closest)return nullptr;
    // The native manager tests its pickup collection in insertion order. Two
    // resident instances can share a spawn point with a few millimetres of
    // difference; choosing the later instance by that difference targets the
    // one the native collision loop does not consume first. Keep the original
    // pointer of the first eligible instance at that spot, rather than treating
    // nearby pointers as interchangeable in the application observer.
    for(std::size_t i=0;i<count;++i){const Pickup& candidate=pickups[i];
        if(nearestSupplyPickup(origin,&candidate,1,healing)&&
           horizontalSquared(candidate.position,closest->position)<=.0625f&&
           std::fabs(candidate.position.y-closest->position.y)<=.25f)return &candidate;
    }
    return closest;
}
inline const Pickup* nearestNativeAmmoPickup(Point origin,const Pickup* pickups,std::size_t count) {
    return nearestNativeSupplyPickup(origin,pickups,count,false);
}
inline const Pickup* nearestNativeHealthPickup(Point origin,const Pickup* pickups,std::size_t count) {
    return nearestNativeSupplyPickup(origin,pickups,count,true);
}
inline int chooseResupplyWeapon(const Weapon* weapons,std::size_t count) {
    // Present an actual firearm to retail pickup handling even when the combat
    // policy would otherwise fall back to the knife after ammunition runs out.
    if(!weapons)return -1;
    for(std::size_t i=0;i<count;++i)if(firearmIndex(weapons[i].index)&&
        weapons[i].ammo>=0&&weapons[i].reserve>=0)return (int)i;
    return -1;
}
inline bool needsAmmoResupply(const Weapon* weapons,std::size_t count) {
    if(chooseWeapon(weapons,count)<0)return true;
    if(!weapons||!count)return false;
    const Weapon& primary=weapons[0];
    // Start returning to a real pickup before the final primary rounds are
    // gone; retaining sidearm ammunition must not postpone that return until
    // both firearms are empty. Native pickup handling still supplies the ammo.
    return firearmIndex(primary.index)&&primary.ammo>=0&&primary.ammo<10&&primary.reserve==0;
}
inline Input supplyApproachInput(Point origin,float yaw,float pitch,float sensitivity,const Pickup* pickup,bool healing) {
    Input result{};
    if(!pickup||!finite(origin)||!activeSupplyPickup(*pickup,healing)||!std::isfinite(yaw)||!std::isfinite(pitch)||
       !std::isfinite(sensitivity)||sensitivity<=0)return result;
    float dx=pickup->position.x-origin.x,dz=pickup->position.z-origin.z;
    float horizontal=std::sqrt(dx*dx+dz*dz);
    float difference=angleDifference(std::atan2(dx,dz)*57.29577951308232f,yaw);
    result.valid=true;result.resupply=true;result.healing=healing;result.pickup=pickup->id;result.targetPosition=pickup->position;
    result.horizontalDistance=horizontal;result.verticalDifference=pickup->position.y-origin.y;
    result.distance=std::sqrt(horizontal*horizontal+result.verticalDifference*result.verticalDifference);
    result.yawError=difference;result.pitchError=angleDifference(0,pitch);
    result.mouseX=mouseDelta(difference,sensitivity);result.mouseY=mouseDelta(result.pitchError,sensitivity);
    if(horizontal>0.35f){
        float absYaw=std::fabs(difference);
        if(absYaw<=65.0f)result.forward=true;
        else if(absYaw<=135.0f){result.left=difference<0;result.right=difference>0;}
        else result.backward=true;
    }
    return result;
}
inline Input approachSupplyPickup(Point origin,float yaw,float pitch,float sensitivity,const Pickup* pickup,bool healing) {
    if(!pickup||!nearestSupplyPickup(origin,pickup,1,healing))return {};
    return supplyApproachInput(origin,yaw,pitch,sensitivity,pickup,healing);
}
inline Input approachAmmoPickup(Point origin,float yaw,float pitch,float sensitivity,const Pickup* pickup) {
    return approachSupplyPickup(origin,yaw,pitch,sensitivity,pickup,false);
}
inline Input approachHealthPickup(Point origin,float yaw,float pitch,float sensitivity,const Pickup* pickup) {
    return approachSupplyPickup(origin,yaw,pitch,sensitivity,pickup,true);
}
inline bool validCombatWeapon(const Weapon& weapon) {
    return usableFirearm(weapon)||(tacticalKnifeIndex(weapon.index)&&weapon.ammo>=0&&weapon.reserve>=0);
}
inline bool validCombatSlot(const Weapon* weapons,std::size_t count,int slot) {
    return weapons&&slot>=0&&(std::size_t)slot<count;
}
inline bool activeCombatWeaponReady(const Weapon* weapons,std::size_t count,
                                    int requestedSlot,int activeSlot) {
    if(!validCombatSlot(weapons,count,requestedSlot)||
       !validCombatSlot(weapons,count,activeSlot)||requestedSlot!=activeSlot)return false;
    const Weapon& active=weapons[activeSlot];
    return validCombatWeapon(active);
}
inline void gateCombatInput(Input& input,const Weapon* weapons,std::size_t count,
                            int requestedSlot,int activeSlot) {
    if(!activeCombatWeaponReady(weapons,count,requestedSlot,activeSlot)){
        input.fire=false;input.reload=false;
    }
}
inline bool naturalPlayerCanAct(int health) { return health>0; }
inline int nativeHealthMaximum(std::uint32_t base,float multiplier) {
    // The kind-0 Mode 6 branch reads role+0x24 and multiplies by role+0x60.
    // This calculation only chooses input; the original pickup restores HP.
    double maximum=(double)base*multiplier;
    if(!base||!std::isfinite(multiplier)||multiplier<=0||!std::isfinite(maximum)||maximum<1||maximum>100000)return 0;
    return (int)maximum;
}
inline bool needsHealthResupply(int health,int maximum,bool alreadySeeking=false) {
    if(health<=0||maximum<=0||health>=maximum)return false;
    // Continue an existing heal search through a small native gain or a pickup
    // cooldown; stop it at a higher boundary to avoid switching goals every poll.
    return (long long)health*100<=(long long)maximum*(alreadySeeking?85:60);
}
inline bool observeNaturalRespawn(int health,bool& observedDeath) {
    if(!naturalPlayerCanAct(health)){observedDeath=true;return false;}
    if(!observedDeath)return false;
    observedDeath=false;return true;
}
inline int chooseCombatWeapon(const Weapon* weapons,std::size_t count,int activeSlot=-1) {
    // The native inventory uses slot 0 for the primary firearm and slot 1 for
    // the sidearm. When the sidearm is active, return to slot 0 only when its
    // magazine or reserve is usable; otherwise preserve the current weapon.
    if(validCombatSlot(weapons,count,1)&&activeSlot==1&&usableFirearm(weapons[0]))return 0;
    if(validCombatSlot(weapons,count,activeSlot)){
        const Weapon& active=weapons[activeSlot];
        if(usableFirearm(active))return activeSlot;
    }
    int firearm=chooseWeapon(weapons,count);if(firearm>=0)return firearm;
    if(!weapons)return -1;
    if(activeSlot>=0&&(std::size_t)activeSlot<count&&tacticalKnifeIndex(weapons[activeSlot].index))return activeSlot;
    for(std::size_t i=0;i<count;++i)if(tacticalKnifeIndex(weapons[i].index))return (int)i;
    return -1;
}
inline int chooseRespawnWeapon(const Weapon* weapons,std::size_t count,int activeSlot=-1) {
    int firearm=chooseWeapon(weapons,count);
    return firearm>=0?firearm:chooseCombatWeapon(weapons,count,activeSlot);
}
inline bool validNaturalFirearmRange(float range) {
    return std::isfinite(range)&&range>=14.f&&range<=36.f;
}
inline Input aimAndMove(Point origin,float yaw,float pitch,float sensitivity,const Target* target,
                        Weapon weapon,unsigned elapsedMs,bool semiautomatic,float firearmRange=36.f) {
    Input result{};
    if(!finite(origin)||!std::isfinite(yaw)||!std::isfinite(pitch)||
       !std::isfinite(sensitivity)||sensitivity<=0||!target||target->health<=0||!finite(target->position)||
       !validNaturalFirearmRange(firearmRange))return result;
    float dx=target->position.x-origin.x,dy=(target->position.y+1.0f)-(origin.y+1.2f),dz=target->position.z-origin.z;
    float horizontal=std::sqrt(dx*dx+dz*dz),distance=std::sqrt(dx*dx+dy*dy+dz*dz);
    if(!std::isfinite(horizontal)||!std::isfinite(distance))return result;
    float wantedYaw=std::atan2(dx,dz)*57.29577951308232f;
    float wantedPitch=-std::atan2(dy,horizontal)*57.29577951308232f;
    float yawError=angleDifference(wantedYaw,yaw),pitchError=angleDifference(wantedPitch,pitch);
    result.yawError=yawError;result.pitchError=pitchError;
    result.mouseX=mouseDelta(yawError,sensitivity);result.mouseY=mouseDelta(pitchError,sensitivity);
    result.target=target->id;result.targetPosition=target->position;result.distance=distance;
    result.horizontalDistance=horizontal;result.verticalDifference=dy;result.valid=true;
    result.staticOccluded=target->staticOccluded;
    result.towerThreat=target->towerThreat;
    bool melee=tacticalKnifeIndex(weapon.index);
    bool firearm=firearmIndex(weapon.index);
    // One range setting controls both the firing limit and the approach band.
    // Keep two metres of approach inside a reduced limit so strafing cannot
    // leave an otherwise reachable enemy just beyond the firing window.
    float lateralBand=firearm&&firearmRange<22.f?firearmRange-2.f:20.f;
    // Let retail collision and movement code decide whether a path is passable.
    if(melee||target->staticOccluded){
        float absYaw=std::fabs(yawError);
        if(horizontal>1.8f){
            if(absYaw<=65.0f)result.forward=true;
            else if(absYaw<=135.0f){result.right=yawError>0;result.left=yawError<0;}
            else result.backward=true;
        }else if(horizontal<0.9f)result.backward=true;
    }else if(firearm&&horizontal<10.0f){
        // Keep firearms outside the enemy's close attack band while retaining aim and fire.
        // The previous six-metre boundary still let the native player enter the
        // damage cluster before lateral movement could separate it.
        result.backward=true;
    }else if(firearm&&horizontal<lateralBand&&distance<=firearmRange){
        // At mid range, continuous native lateral input reduces stationary damage intake
        // while keeping the target inside the firearm's native effective range.
        result.right=yawError>=0.0f;
        result.left=yawError<0.0f;
    }else if(horizontal>8.0f){
        float absYaw=std::fabs(yawError);
        if(absYaw<=65.0f)result.forward=true;
        else if(absYaw<=135.0f){
            // At long range, strafing alone can rotate toward an enemy without
            // closing distance. Keep native forward pressure while turning;
            // closer firearm bands retain their existing lateral spacing.
            result.forward=horizontal>lateralBand;
            result.right=yawError>0;result.left=yawError<0;
        }
        else result.backward=true;
    }else if(horizontal<2.5f){
        result.backward=true;
    }
    bool aimed=std::fabs(yawError)<=2.0f&&std::fabs(pitchError)<=2.5f;
    bool trigger=semiautomatic?(elapsedMs%1200<140):(elapsedMs%1200<850);
    float attackRange=melee?2.f:firearm?firearmRange:36.f;
    result.fire=!target->staticOccluded&&(melee||weapon.ammo>0)&&distance<=attackRange&&aimed&&trigger;
    if(weapon.ammo<=0&&weapon.reserve>0)result.fire=false;
    result.reload=weapon.ammo<=0&&weapon.reserve>0&&elapsedMs%3000<180;
    return result;
}
inline Input closeRangeMovementPulse(Input input,unsigned elapsedMs,bool melee) {
    if(!input.valid||melee||input.horizontalDistance<2.5f||input.horizontalDistance>8.0f||
       input.forward||input.backward||input.left||input.right)return input;
    // Keep a living firearm moving through the native collision/input path
    // while it holds the close-range firing window. The previous 180/900 ms
    // pulse left the player stationary for most of each enemy attack cycle.
    const unsigned periodMs=500,pulseMs=320;
    unsigned pulse=elapsedMs/periodMs;
    if(elapsedMs%periodMs<pulseMs){input.left=(pulse%2)==0;input.right=!input.left;}
    return input;
}
}
