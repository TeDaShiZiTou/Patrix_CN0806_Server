#pragma once
#include <cmath>
#include <cstdint>

namespace reborn::pveqa {
// QA input policy only. Samples and damage observations are read from the
// authority; this helper never changes game health, position, clocks or results.
struct CombatProgressSample {
    std::uint32_t target=0xffffffffu;
    int health=0;
    float distance=0;
    bool eligible=false;
};
struct CombatProgressInput {
    bool recovery=false,suppressFire=false,left=false,right=false;
};
struct CombatProgress {
    static constexpr std::uint32_t stallMs=8000,recoveryMs=1800,damageObserveMs=750,skipMs=10000;
    static constexpr unsigned maxStallsBeforeSkip=3;
    static constexpr float distanceProgress=.4f;
    enum class Damage { None,Player,Other };
    static constexpr std::uint32_t invalidTarget=0xffffffffu;
    std::uint32_t target=invalidTarget,windowStartedAt=0,recoveryStartedAt=0,damageObservedAt=0;
    std::uint32_t skipTarget=invalidTarget,skipStartedAt=0;
    int health=0;
    float bestDistance=0;
    unsigned stallCount=0;
    bool initialized=false,active=false,observingDamage=false,nextRight=true,recoveryRight=true;

    void reset() {*this={};}
    void cancelForDamage(std::uint32_t now) {
        active=false;observingDamage=true;damageObservedAt=now;
    }
    bool skipActive(std::uint32_t now) {
        if(skipTarget==invalidTarget)return false;
        if((std::uint32_t)(now-skipStartedAt)>=skipMs){
            skipTarget=invalidTarget;skipStartedAt=0;stallCount=0;initialized=false;active=false;observingDamage=false;
            return false;
        }
        return true;
    }
    void clearSkipAndRestart(std::uint32_t now) {
        skipTarget=invalidTarget;skipStartedAt=0;stallCount=0;
        active=false;observingDamage=false;recoveryStartedAt=0;windowStartedAt=now;
    }
    Damage observeDamage(std::uint32_t id,int before,int after,int shooter,int element,std::uint32_t now) {
        if(!initialized || id!=target || before<=after)return Damage::None;
        if(after<=0){reset();return shooter==0 && element==0?Damage::Player:Damage::Other;}
        health=after;cancelForDamage(now);
        if(shooter==0 && element==0){
            windowStartedAt=now;observingDamage=false;stallCount=0;skipTarget=invalidTarget;skipStartedAt=0;
            return Damage::Player;
        }
        // Environmental/assist damage (including element 127) cancels a
        // current sidestep, but cannot certify that player fire was effective.
        return Damage::Other;
    }
    CombatProgressInput input() const {
        if(!active)return {};
        return {true,true,!recoveryRight,recoveryRight};
    }
    bool holdsTarget(std::uint32_t candidate,int candidateHealth) const {
        return initialized && active && candidate!=invalidTarget && candidate==target && candidateHealth>0;
    }
    CombatProgressInput update(CombatProgressSample sample,std::uint32_t now) {
        if(!sample.eligible || sample.target==0xffffffffu || sample.health<=0 ||
           !std::isfinite(sample.distance) || sample.distance<0){reset();return {};}
        if(!initialized || sample.target!=target){
            initialized=true;target=sample.target;health=sample.health;
            bestDistance=sample.distance;windowStartedAt=now;stallCount=0;
            active=false;observingDamage=false;recoveryStartedAt=0;damageObservedAt=0;
            nextRight=true;recoveryRight=true;return {};
        }
        bool hpDropped=sample.health<health;health=sample.health;
        if(sample.distance<=bestDistance-distanceProgress){
            bestDistance=sample.distance;windowStartedAt=now;
            active=false;observingDamage=false;stallCount=0;return {};
        }
        if(hpDropped)cancelForDamage(now);
        if(observingDamage){
            if((std::uint32_t)(now-damageObservedAt)<damageObserveMs)return {};
            observingDamage=false;
        }
        if(active){
            if((std::uint32_t)(now-recoveryStartedAt)<recoveryMs)return input();
            // Explicitly release every override at the deadline and allow a
            // fresh bounded firing window; recovery is never a latched mode.
            active=false;windowStartedAt=now;return {};
        }
        if((std::uint32_t)(now-windowStartedAt)<stallMs)return {};
        ++stallCount;
        if(stallCount>=maxStallsBeforeSkip){
            skipTarget=target;skipStartedAt=now;active=false;observingDamage=false;windowStartedAt=now;
            return {};
        }
        active=true;recoveryStartedAt=now;recoveryRight=nextRight;nextRight=!nextRight;
        return input();
    }
};
}
