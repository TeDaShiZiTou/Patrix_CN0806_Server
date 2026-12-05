#pragma once
#include "pve_route_qa.h"
#include <cstddef>
#include <cstdint>

namespace reborn::pveqa {
struct GroundPath { const Point* points; std::size_t count; const char* name; };
#include "pve_cancer_paths.inc"
struct CancerWalk {
    int path=-1;
    std::size_t step=0;
    void reset() {path=-1;step=0;}
    bool active() const {return path>=0 && path<3 && step<cancerPaths[path].count;}
    bool begin(Point origin) {
        if(!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z) || origin.y>=3)return false;
        float nearest=1e30f;
        for(int i=0;i<3;++i){float d=horizontalSquared(origin,cancerPaths[i].points[0]);if(d<nearest){nearest=d;path=i;}}
        step=0;return path>=0;
    }
    bool advance(Point origin) {
        if(!active())return false;
        Point next=cancerPaths[path].points[step];
        // Reaching the XZ coordinate from underneath a ramp is not progress.
        if(horizontalSquared(origin,next)<=1 && std::fabs(origin.y-next.y)<=1.5f){++step;return true;}
        return false;
    }
    bool recoverUnderRamp(Point origin) {
        if(!active() || path==2 || !std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z))return false;
        Point next=cancerPaths[path].points[step];
        if(origin.y>=3 || next.y-origin.y<=1.5f || horizontalSquared(origin,next)>1)return false;
        // The two shorter native AI paths can reach the footprint below a
        // steep ramp without ascending it. Use the independently walked ramp.
        path=2;step=0;return true;
    }
    Point target() const {return active()?cancerPaths[path].points[step]:Point{};}
};

// Input-only recovery for the native height break at path0403 waypoint 2.
// The caller aims at target and applies only the returned key requests through
// the ordinary DirectInput sample path; position and match state stay native.
struct CancerAscentCommand {
    Point target{};
    bool active=false;
    bool jump=false;
    bool jetpack=false;
    bool forward=false;
    bool complete=false;
    bool failed=false;
};
struct CancerAscent {
    enum class Phase {Idle,JumpPulse,JumpObserve,JetPulse,Ascend,JetRelease,Landing,AbortJetFinishOn,AbortJetFinishOff,AbortJetGap,AbortJetRelease,Complete,Failed};
    static constexpr std::uint32_t jumpPulseMs=180;
    static constexpr std::uint32_t jumpObserveMs=800;
    static constexpr std::uint32_t jetPulseMs=200;
    static constexpr std::uint32_t jetReleaseGapMs=80;
    static constexpr std::uint32_t ascentLimitMs=6000;
    static constexpr std::uint32_t noProgressLimitMs=2500;
    static constexpr std::uint32_t landingLimitMs=2200;
    // The native ascent is considered complete once the actor is within 1.5 m
    // horizontally and above the ramp. Keep the grounded waypoint check on
    // that same footprint: the final flight toggle introduces a small native
    // drift, so a stricter 1 m landing gate can strand an actor in Landing.
    static constexpr float waypointHorizontalToleranceSquared=2.25f;
    static constexpr float waypointHeightTolerance=1.5f;

    Phase phase=Phase::Idle;
    std::uint32_t phaseAt=0;
    std::uint32_t progressAt=0;
    unsigned jumpAttempts=0;
    // Tracks the toggle state, not whether the DirectInput E key is held.
    bool jetpackOn=false;
    bool terminalReleasePending=false;
    // A failed attempt must leave the original launch window before it can
    // re-enter it. This prevents a terminal failure at the ramp from
    // immediately starting the same bounded attempt again.
    bool retryLeftLaunchWindow=false;
    float jumpOriginY=0;
    float highestY=0;
    Point progressPosition{};

    static bool finite(Point p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    static Point launchWaypoint() {return cancer_path0403[1];}
    static Point waypoint() {return cancer_path0403[2];}
    static bool reached(Point origin) {
        Point goal=waypoint();
        return horizontalSquared(origin,goal)<=waypointHorizontalToleranceSquared &&
            std::fabs(origin.y-goal.y)<=waypointHeightTolerance;
    }
    bool active() const {return phase!=Phase::Idle && phase!=Phase::Complete && phase!=Phase::Failed;}
    bool engaged() const {return phase!=Phase::Idle;}
    bool needsInput() const {return active() || terminalReleasePending;}
    // The route may be reset only after a sampled key-up edge. While the
    // toggle is on, including ordinary pulse/release phases, keep its owner.
    bool needsRelease() const {return terminalReleasePending || jetpackOn || phase==Phase::AbortJetFinishOn || phase==Phase::AbortJetFinishOff || phase==Phase::AbortJetGap || phase==Phase::AbortJetRelease;}
    void reset() {phase=Phase::Idle;phaseAt=progressAt=0;jumpAttempts=0;jetpackOn=false;terminalReleasePending=false;retryLeftLaunchWindow=false;jumpOriginY=highestY=0;progressPosition={};}
    void cancel(std::uint32_t now) {if(engaged() && phase!=Phase::Complete && phase!=Phase::Failed)fail(now);}
    void observeRetryPosition(Point origin) {
        if(phase==Phase::Failed && !needsRelease() && finite(origin) &&
           horizontalSquared(origin,launchWaypoint())>4.0f)retryLeftLaunchWindow=true;
    }
    bool retryReturnTarget(Point origin,Point* target) {
        if(!target)return false;
        *target=waypoint();
        if(phase!=Phase::Failed || needsRelease() || !finite(origin))return false;
        // Use the same two-metre horizontal window as begin(). Once the
        // native actor has left it, keep targeting launch until it returns.
        float distanceSquared=horizontalSquared(origin,launchWaypoint());
        observeRetryPosition(origin);
        // Once back in the inclusive begin window, restore the ordinary
        // ascent target before begin() takes ownership of the input sample.
        if(!retryLeftLaunchWindow || distanceSquared<=4.0f)return false;
        *target=launchWaypoint();return true;
    }
    bool begin(int pathIndex,std::size_t waypointIndex,Point origin,std::uint32_t now) {
        Point goal=waypoint();
        Point launch=launchWaypoint();
        bool fresh=phase==Phase::Idle;
        bool returned=phase==Phase::Failed && !needsRelease() && retryLeftLaunchWindow;
        if((!fresh && !returned) || pathIndex!=2 || waypointIndex!=2 || !finite(origin) ||
           horizontalSquared(origin,launch)>4.0f || goal.y-origin.y<=waypointHeightTolerance)return false;
        if(returned)reset();
        phase=Phase::JumpPulse;phaseAt=now;progressAt=now;jumpAttempts=1;
        jumpOriginY=origin.y;highestY=origin.y;progressPosition=origin;return true;
    }
    void fail(std::uint32_t now) {
        // jetpackOn tracks the game's toggle state, not the DirectInput E-key
        // edge. Cancellation must still enter the matching release sequence
        // while flight is active; only an abort sequence already in progress
        // is immutable across repeated route-reset requests.
        if(phase==Phase::AbortJetFinishOn || phase==Phase::AbortJetFinishOff ||
           phase==Phase::AbortJetGap || phase==Phase::AbortJetRelease)return;
        if(phase==Phase::JetPulse){
            if(jetpackOn)phase=Phase::AbortJetFinishOn;
            else phase=Phase::Failed;
        }else if(phase==Phase::JetRelease){phase=Phase::AbortJetFinishOff;}
        else if(jetpackOn){phase=Phase::AbortJetRelease;phaseAt=now;}
        else {phase=Phase::Failed;terminalReleasePending=true;}
    }
    CancerAscentCommand command(bool active=false,bool jump=false,bool jetpack=false,bool forward=false) const {
        CancerAscentCommand value;value.target=waypoint();value.active=active;
        value.jump=jump;value.jetpack=jetpack;value.forward=forward;
        value.complete=phase==Phase::Complete;value.failed=phase==Phase::Failed;return value;
    }
    CancerAscentCommand terminalCommand() {
        if(phase==Phase::Failed && terminalReleasePending)terminalReleasePending=false;
        return command();
    }
    CancerAscentCommand abortCommand() {
        switch(phase) {
        case Phase::AbortJetFinishOn:case Phase::AbortJetFinishOff:case Phase::AbortJetRelease:
            return command(true,false,true,false);
        case Phase::AbortJetGap:
            return command(true);
        default:
            return terminalCommand();
        }
    }
    CancerAscentCommand update(Point origin,std::uint32_t now) {
        if(phase==Phase::Idle)return command();
        if(phase==Phase::Complete || phase==Phase::Failed){
            return terminalCommand();
        }
        if(phase==Phase::AbortJetFinishOn){
            if(now-phaseAt<jetPulseMs)return command(true,false,true,false);
            phase=Phase::AbortJetGap;phaseAt=now;return command(true);
        }
        if(phase==Phase::AbortJetFinishOff){
            if(now-phaseAt<jetPulseMs)return command(true,false,true,false);
            jetpackOn=false;phase=Phase::Failed;return command();
        }
        if(phase==Phase::AbortJetGap){
            if(now-phaseAt<jetReleaseGapMs)return command(true);
            phase=Phase::AbortJetRelease;phaseAt=now;return command(true,false,true,false);
        }
        if(phase==Phase::AbortJetRelease){
            if(now-phaseAt<jetPulseMs)return command(true,false,true,false);
            jetpackOn=false;phase=Phase::Failed;return command();
        }
        if(!finite(origin)){fail(now);return abortCommand();}
        std::uint32_t elapsed=now-phaseAt;
        switch(phase) {
        case Phase::JumpPulse:
            if(elapsed<jumpPulseMs)return command(true,true,false,true);
            phase=Phase::JumpObserve;phaseAt=now;
            return command(true,false,false,true);
        case Phase::JumpObserve:
            if(origin.y>=jumpOriginY+0.35f){phase=Phase::JetPulse;phaseAt=now;return command(true,false,false,true);}
            if(elapsed>=jumpObserveMs){
                if(jumpAttempts>=2){fail(now);return abortCommand();}
                ++jumpAttempts;phase=Phase::JumpPulse;phaseAt=now;jumpOriginY=origin.y;
                return command(true,true,false,true);
            }
            return command(true,false,false,true);
        case Phase::JetPulse:
            if(!jetpackOn){jetpackOn=true;phaseAt=now;return command(true,false,true,true);}
            if(elapsed<jetPulseMs)return command(true,false,true,true);
            phase=Phase::Ascend;phaseAt=now;progressAt=now;highestY=origin.y;progressPosition=origin;
            return command(true,false,false,true);
        case Phase::Ascend: {
            if(origin.y>highestY+0.25f || horizontalSquared(origin,progressPosition)>0.25f){
                if(origin.y>highestY)highestY=origin.y;
                progressAt=now;progressPosition=origin;
            }
            Point goal=waypoint();
            if(horizontalSquared(origin,goal)<=waypointHorizontalToleranceSquared && origin.y>=goal.y-0.75f){
                phase=Phase::JetRelease;phaseAt=now;return command(true,false,true,false);
            }
            if(elapsed>=ascentLimitMs || now-progressAt>=noProgressLimitMs || origin.y>goal.y+3.0f){
                fail(now);return abortCommand();
            }
            return command(true,false,false,true);
        }
        case Phase::JetRelease:
            if(elapsed<jetPulseMs)return command(true,false,true,false);
            jetpackOn=false;phase=Phase::Landing;phaseAt=now;return command(true);
        case Phase::Landing:
            if(reached(origin)){phase=Phase::Complete;return command();}
            if(elapsed>=landingLimitMs){fail(now);return abortCommand();}
            return command(true);
        case Phase::AbortJetRelease:
            return command(true,false,true,false);
        case Phase::AbortJetFinishOn:case Phase::AbortJetFinishOff:case Phase::AbortJetGap:
            return command();
        case Phase::Idle:case Phase::Complete:case Phase::Failed:
            return command();
        }
        fail(now);return abortCommand();
    }
};

// Bounded, input-only jump/jetpack traversal for a nearby native health pickup
// on a disconnected upper floor. The target and launch points are observations;
// the retail actor transform and pickup collision remain authoritative.
struct NativePickupAscentCommand {
    Point target{};
    bool active=false;
    bool jump=false;
    bool jetpack=false;
    bool forward=false;
    bool complete=false;
    bool failed=false;
};
struct NativePickupAscent {
    enum class Phase {Idle,JumpPulse,JumpObserve,JetPulse,Ascend,JetRelease,Landing,
        AbortJetFinishOn,AbortJetFinishOff,AbortJetGap,AbortJetRelease,Complete,Failed};
    static constexpr std::uint32_t jumpPulseMs=180;
    static constexpr std::uint32_t jumpObserveMs=800;
    static constexpr std::uint32_t jetPulseMs=200;
    static constexpr std::uint32_t jetReleaseGapMs=80;
    static constexpr std::uint32_t ascentLimitMs=6000;
    static constexpr std::uint32_t noProgressLimitMs=2500;
    static constexpr std::uint32_t landingLimitMs=2200;
    static constexpr float arrivalHorizontalSquared=2.25f;
    static constexpr float arrivalHeight=1.5f;

    Phase phase=Phase::Idle;
    Point launch{};
    Point goal{};
    Point progressPosition{};
    std::uint32_t phaseAt=0;
    std::uint32_t progressAt=0;
    unsigned jumpAttempts=0;
    float jumpOriginY=0;
    float highestY=0;
    bool jetpackOn=false;
    bool terminalReleasePending=false;

    static bool finite(Point p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    bool active() const {return phase!=Phase::Idle&&phase!=Phase::Complete&&phase!=Phase::Failed;}
    bool engaged() const {return phase!=Phase::Idle;}
    bool needsInput() const {return active()||terminalReleasePending;}
    bool needsRelease() const {return terminalReleasePending||jetpackOn||phase==Phase::AbortJetFinishOn||
        phase==Phase::AbortJetFinishOff||phase==Phase::AbortJetGap||phase==Phase::AbortJetRelease;}
    bool reached(Point origin) const {
        return horizontalSquared(origin,goal)<=arrivalHorizontalSquared&&std::fabs(origin.y-goal.y)<=arrivalHeight;
    }
    void reset() {
        phase=Phase::Idle;launch={};goal={};progressPosition={};phaseAt=progressAt=0;
        jumpAttempts=0;jumpOriginY=highestY=0;jetpackOn=false;terminalReleasePending=false;
    }
    bool begin(Point origin,Point destination,std::uint32_t now) {
        if(phase!=Phase::Idle||!finite(origin)||!finite(destination)||
           destination.y-origin.y<=2.5f||horizontalSquared(origin,destination)>36.0f)return false;
        launch=origin;goal=destination;phase=Phase::JumpPulse;phaseAt=progressAt=now;
        jumpAttempts=1;jumpOriginY=highestY=origin.y;progressPosition=origin;return true;
    }
    void fail(std::uint32_t now) {
        if(phase==Phase::AbortJetFinishOn||phase==Phase::AbortJetFinishOff||
           phase==Phase::AbortJetGap||phase==Phase::AbortJetRelease)return;
        if(phase==Phase::JetPulse){if(jetpackOn)phase=Phase::AbortJetFinishOn;else phase=Phase::Failed;}
        else if(phase==Phase::JetRelease)phase=Phase::AbortJetFinishOff;
        else if(jetpackOn){phase=Phase::AbortJetRelease;phaseAt=now;}
        else {phase=Phase::Failed;terminalReleasePending=true;}
    }
    NativePickupAscentCommand command(bool active=false,bool jump=false,bool jetpack=false,bool forward=false) const {
        NativePickupAscentCommand value;value.target=goal;value.active=active;
        value.jump=jump;value.jetpack=jetpack;value.forward=forward;
        value.complete=phase==Phase::Complete;value.failed=phase==Phase::Failed;return value;
    }
    NativePickupAscentCommand terminalCommand() {
        if(phase==Phase::Failed&&terminalReleasePending)terminalReleasePending=false;
        return command();
    }
    NativePickupAscentCommand abortCommand() {
        switch(phase) {
        case Phase::AbortJetFinishOn:case Phase::AbortJetFinishOff:case Phase::AbortJetRelease:
            return command(true,false,true,false);
        case Phase::AbortJetGap:return command(true);
        default:return terminalCommand();
        }
    }
    NativePickupAscentCommand update(Point origin,std::uint32_t now) {
        if(phase==Phase::Idle)return command();
        if(phase==Phase::Complete||phase==Phase::Failed)return terminalCommand();
        if(phase==Phase::AbortJetFinishOn){
            if(now-phaseAt<jetPulseMs)return command(true,false,true,false);
            phase=Phase::AbortJetGap;phaseAt=now;return command(true);
        }
        if(phase==Phase::AbortJetFinishOff){
            if(now-phaseAt<jetPulseMs)return command(true,false,true,false);
            jetpackOn=false;phase=Phase::Failed;return command();
        }
        if(phase==Phase::AbortJetGap){
            if(now-phaseAt<jetReleaseGapMs)return command(true);
            phase=Phase::AbortJetRelease;phaseAt=now;return command(true,false,true,false);
        }
        if(phase==Phase::AbortJetRelease){
            if(now-phaseAt<jetPulseMs)return command(true,false,true,false);
            jetpackOn=false;phase=Phase::Failed;return command();
        }
        if(!finite(origin)){fail(now);return abortCommand();}
        std::uint32_t elapsed=now-phaseAt;
        switch(phase) {
        case Phase::JumpPulse:
            if(elapsed<jumpPulseMs)return command(true,true,false,true);
            phase=Phase::JumpObserve;phaseAt=now;return command(true,false,false,true);
        case Phase::JumpObserve:
            if(origin.y>=jumpOriginY+0.35f){phase=Phase::JetPulse;phaseAt=now;return command(true,false,false,true);}
            if(elapsed>=jumpObserveMs){
                if(jumpAttempts>=2){fail(now);return abortCommand();}
                ++jumpAttempts;phase=Phase::JumpPulse;phaseAt=now;jumpOriginY=origin.y;
                return command(true,true,false,true);
            }
            return command(true,false,false,true);
        case Phase::JetPulse:
            if(!jetpackOn){jetpackOn=true;phaseAt=now;return command(true,false,true,true);}
            if(elapsed<jetPulseMs)return command(true,false,true,true);
            phase=Phase::Ascend;phaseAt=now;progressAt=now;highestY=origin.y;progressPosition=origin;
            return command(true,false,false,true);
        case Phase::Ascend:
            if(origin.y>highestY+0.25f||horizontalSquared(origin,progressPosition)>0.25f){
                if(origin.y>highestY)highestY=origin.y;
                progressAt=now;progressPosition=origin;
            }
            if(horizontalSquared(origin,goal)<=arrivalHorizontalSquared&&origin.y>=goal.y-0.75f){
                phase=Phase::JetRelease;phaseAt=now;return command(true,false,true,false);
            }
            if(elapsed>=ascentLimitMs||now-progressAt>=noProgressLimitMs||origin.y>goal.y+3.0f){
                fail(now);return abortCommand();
            }
            return command(true,false,false,true);
        case Phase::JetRelease:
            if(elapsed<jetPulseMs)return command(true,false,true,false);
            jetpackOn=false;phase=Phase::Landing;phaseAt=now;return command(true);
        case Phase::Landing:
            if(reached(origin)){phase=Phase::Complete;return command();}
            if(elapsed>=landingLimitMs){fail(now);return abortCommand();}
            return command(true);
        case Phase::Idle:case Phase::Complete:case Phase::Failed:
        case Phase::AbortJetFinishOn:case Phase::AbortJetFinishOff:case Phase::AbortJetGap:case Phase::AbortJetRelease:
            return command();
        }
        fail(now);return abortCommand();
    }
};

// Native actor transforms can be unavailable for a few input samples while
// the scene graph or route classification catches up. Keep the last finite
// position for a short, explicit grace window; callers still decide whether a
// missing sample is terminal (for example, a known death or match end).
struct CancerAscentPositionCache {
    static constexpr std::uint32_t holdMs=500;
    Point value{};
    std::uint32_t sampledAt=0;
    bool valid=false;

    static bool finite(Point position) {
        return std::isfinite(position.x)&&std::isfinite(position.y)&&std::isfinite(position.z);
    }
    void reset() {value={};sampledAt=0;valid=false;}
    bool remember(Point position,std::uint32_t now) {
        if(!finite(position))return false;
        value=position;sampledAt=now;valid=true;return true;
    }
    bool read(std::uint32_t now,Point* out) const {
        if(!out || !valid || now-sampledAt>holdMs)return false;
        *out=value;return true;
    }
    std::uint32_t age(std::uint32_t now) const {return valid?now-sampledAt:0xffffffffu;}
};
}
