#include "pve_walk_qa.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace reborn::pveqa;
static unsigned checks;
static void check(bool value,const char* label) {++checks;if(!value){std::fprintf(stderr,"FAIL %s\n",label);std::exit(1);}}
int main() {
    for(int i=0;i<3;++i){
        CancerWalk route;
        check(route.begin(cancerPaths[i].points[0]) && route.path==i,"nearest native ramp");
        for(std::size_t n=0;n<cancerPaths[i].count;++n){
            Point goal=cancerPaths[i].points[n];Point underneath=goal;underneath.y-=2;
            check(!route.advance(underneath) && route.step==n,"height required at waypoint");
            Point away=goal;away.x+=1.1f;
            check(!route.advance(away) && route.step==n,"horizontal arrival required");
            check(route.advance(goal) && route.step==n+1,"ordered waypoint arrival");
        }
        check(!route.active() && !route.advance(cancerPaths[i].points[0]),"completed route stays completed");
        route.reset();check(route.path==-1 && route.step==0,"next palace clears path");
    }
    CancerWalk route;
    check(!route.begin({239.4f,5.6f,94}) && route.path==-1,"upper platform preserves direct return");
    check(!route.begin({0,std::numeric_limits<float>::quiet_NaN(),0}),"invalid position rejected");
    check(!route.begin({std::numeric_limits<float>::infinity(),0,0}),"invalid X rejected");
    check(!route.active() && !route.advance({}),"empty path does not progress");
    check(!route.recoverUnderRamp({}),"empty path does not recover");
    for(int i=0;i<2;++i){
        CancerWalk stalled;stalled.begin(cancerPaths[i].points[0]);
        stalled.advance(cancerPaths[i].points[0]);stalled.advance(cancerPaths[i].points[1]);
        Point below=cancerPaths[i].points[2];below.y=0;
        Point distant=below;distant.x+=2;
        check(!stalled.recoverUnderRamp(distant),"normal distant approach keeps selected path");
        check(!stalled.recoverUnderRamp(cancerPaths[i].points[2]),"reached upper ramp does not reroute");
        check(stalled.recoverUnderRamp(below) && stalled.path==2 && stalled.step==0,"under-ramp stall uses independently walked return route");
        check(!stalled.recoverUnderRamp(below),"known return path does not loop through fallback");
    }
    const Point ascentGoal=cancer_path0403[2];
    const Point ascentLaunch=CancerAscent::launchWaypoint();
    Point ascentStart=ascentLaunch;ascentStart.y=0.001f;
    CancerAscent ascent;
    check(!ascent.begin(1,2,ascentStart,1000),"ascent is limited to path0403");
    check(!ascent.begin(2,1,ascentStart,1000),"ascent is limited to waypoint 2");
    Point farStart=ascentStart;farStart.x-=3.0f;
    check(!ascent.begin(2,2,farStart,1000),"ascent requires the native waypoint approach");
    Point alreadyAtLaunchHeight=ascentLaunch;alreadyAtLaunchHeight.y=ascentGoal.y;
    check(!ascent.begin(2,2,alreadyAtLaunchHeight,1000),"ascent is unnecessary at waypoint height");
    check(ascent.begin(2,2,ascentStart,1000),"native under-ramp position starts ascent");
    auto input=ascent.update(ascentStart,1000);
    check(input.active && input.jump && input.forward && !input.jetpack &&
          input.target.x==ascentGoal.x && input.target.y==ascentGoal.y && input.target.z==ascentGoal.z,
          "ascent emits aimed native jump and forward input");
    input=ascent.update(ascentStart,1180);
    check(input.active && !input.jump && input.forward,"jump is released before observing lift");
    Point airborne=ascentStart;airborne.y+=0.5f;
    input=ascent.update(airborne,1300);
    check(input.active && !input.jetpack && input.forward,"jetpack waits for native jump height");
    input=ascent.update(airborne,1301);
    check(input.active && input.jetpack && input.forward,"observed lift requests one jetpack pulse");
    input=ascent.update(airborne,1501);
    check(input.active && !input.jetpack && input.forward,"jetpack pulse is released while ascending");
    input=ascent.update(airborne,1521);
    check(input.active && !input.jetpack && input.forward && ascent.phase==CancerAscent::Phase::Ascend,"jetpack toggle key is up during native ascent");
    Point nearTop=ascentGoal;nearTop.y-=0.5f;
    input=ascent.update(nearTop,1600);
    check(input.active && input.jetpack && !input.forward,"native height and horizontal progress request flight release");
    input=ascent.update(nearTop,1781);
    check(input.active && input.jetpack && !input.forward,"flight toggle press remains held for its bounded pulse");
    input=ascent.update(nearTop,1800);
    check(input.active && !input.jump && !input.jetpack && !input.forward && ascent.phase==CancerAscent::Phase::Landing,"flight toggle key releases before landing observation");
    Point driftedLanding=ascentGoal;driftedLanding.x+=1.2f;driftedLanding.y-=0.5f;
    input=ascent.update(driftedLanding,1900);
    check(input.complete && !input.active && !input.failed,"landing accepts the same 1.5m native drift footprint as ascent");

    CancerAscent retry;
    check(retry.begin(2,2,ascentStart,2000),"bounded retry case begins");
    retry.update(ascentStart,2000);
    input=retry.update(ascentStart,2180);
    check(input.active && !input.jump && retry.phase==CancerAscent::Phase::JumpObserve,"first jump enters native lift observation");
    input=retry.update(ascentStart,2980);
    check(input.active && input.jump && retry.jumpAttempts==2,"one failed jump permits one retry");
    retry.update(ascentStart,3160);
    input=retry.update(ascentStart,3960);
    check(input.failed && !input.active && retry.jumpAttempts==2,"repeated no-lift ends without unbounded input");

    CancerAscent returnedRetry;
    check(returnedRetry.begin(2,2,ascentStart,10000),"return-gated retry begins from the native launch approach");
    returnedRetry.update(ascentStart,10000);
    returnedRetry.update(ascentStart,10180);
    Point awayFromLaunch=ascentStart;awayFromLaunch.x+=3.0f;
    Point awayAirborne=awayFromLaunch;awayAirborne.y+=0.5f;
    returnedRetry.update(awayAirborne,10300);
    returnedRetry.update(awayAirborne,10301);
    returnedRetry.update(awayAirborne,10501);
    input=returnedRetry.update(awayAirborne,13002);
    check(input.active && input.jetpack && returnedRetry.phase==CancerAscent::Phase::AbortJetRelease,
          "no-progress ascent aborts through the native jetpack release sequence");
    Point retryTarget=CancerAscent::waypoint();
    check(!returnedRetry.retryReturnTarget(awayAirborne,&retryTarget) && returnedRetry.needsRelease(),
          "retry routing remains blocked until the abort toggle key is released");
    input=returnedRetry.update(awayAirborne,13202);
    check(input.failed && !input.active && !input.jetpack && !returnedRetry.needsRelease(),
          "aborted ascent consumes its final key-up sample before retry routing");
    check(!returnedRetry.begin(2,2,ascentStart,13203),
          "failed ascent cannot immediately restart inside the launch window");
    check(!returnedRetry.retryReturnTarget(ascentStart,&retryTarget) &&
          retryTarget.x==CancerAscent::waypoint().x && retryTarget.y==CancerAscent::waypoint().y &&
          retryTarget.z==CancerAscent::waypoint().z,
          "first failed sample keeps its native route target until it leaves launch window");
    check(returnedRetry.retryReturnTarget(awayAirborne,&retryTarget) &&
          retryTarget.x==ascentLaunch.x && retryTarget.y==ascentLaunch.y && retryTarget.z==ascentLaunch.z,
          "after leaving launch window, native route steers back to original launch waypoint");
    check(!returnedRetry.begin(2,2,awayAirborne,13204),
          "failed ascent remains blocked while outside the existing launch gate");
    Point outsideGate=ascentLaunch;outsideGate.x+=2.01f;
    check(!returnedRetry.begin(2,2,outsideGate,13205),
          "failed ascent cannot re-enter beyond the unchanged two-metre gate");
    Point gateEdge=ascentLaunch;gateEdge.x+=2.0f;
    check(!returnedRetry.retryReturnTarget(gateEdge,&retryTarget) &&
          retryTarget.x==CancerAscent::waypoint().x &&
          retryTarget.y==CancerAscent::waypoint().y &&
          retryTarget.z==CancerAscent::waypoint().z,
          "returning inside the begin gate restores the ascent target before input ownership");
    check(returnedRetry.begin(2,2,gateEdge,13206) && returnedRetry.jumpAttempts==1,
          "natural return at the inclusive two-metre boundary permits one fresh bounded attempt");

    CancerAscent wraparound;
    const std::uint32_t wrapStart=std::numeric_limits<std::uint32_t>::max()-100;
    check(wraparound.begin(2,2,ascentStart,wrapStart),"tick-wrap case begins");
    input=wraparound.update(ascentStart,wrapStart);
    check(input.jump,"tick-wrap starts with the same native jump request");
    input=wraparound.update(ascentStart,79);
    check(input.active && !input.jump && wraparound.phase==CancerAscent::Phase::JumpObserve,"unsigned elapsed time survives tick wrap");

    CancerAscent cancelJump;
    check(cancelJump.begin(2,2,ascentStart,3000),"cancel jump case begins");
    input=cancelJump.update(ascentStart,3000);
    check(input.jump && input.forward,"jump cancel case presses native jump");
    cancelJump.cancel(3050);
    input=cancelJump.update(ascentStart,3050);
    check(input.failed && !input.active && !input.jump && !input.jetpack && !input.forward && !cancelJump.active(),"route cancel emits a terminal key-up sample for jump and forward");
    check(!cancelJump.needsInput(),"terminal key-up sample is consumed exactly once");
    check(!cancelJump.begin(2,2,ascentStart,3100),"terminal ascent cannot silently reuse stale route state");
    cancelJump.reset();
    check(cancelJump.begin(2,2,ascentStart,3100),"route reset permits the next ascent attempt");

    CancerAscent invalidPosition;
    check(invalidPosition.begin(2,2,ascentStart,3200),"invalid position recovery case begins");
    input=invalidPosition.update(ascentStart,3200);
    check(input.jump && input.forward,"invalid position case initially presses movement keys");
    input=invalidPosition.update({std::numeric_limits<float>::quiet_NaN(),0,0},3210);
    check(input.failed && !input.active && !input.jump && !input.jetpack && !input.forward,"invalid native position failure emits a fully released input sample");
    check(!invalidPosition.needsInput(),"invalid position terminal release is consumed");

    CancerAscentPositionCache positionCache;
    Point cachedPosition={250.9f,1.4f,108.1f};Point heldPosition{};
    check(positionCache.remember(cachedPosition,1000),"finite native position enters bounded cache");
    check(positionCache.read(1500,&heldPosition) && heldPosition.x==cachedPosition.x &&
          heldPosition.y==cachedPosition.y && heldPosition.z==cachedPosition.z,
          "transient sample loss reuses the last native position through the grace window");
    check(!positionCache.read(1501,&heldPosition),"position cache expires after its bounded grace window");
    check(!positionCache.remember({std::numeric_limits<float>::quiet_NaN(),0,0},2000),
          "invalid native position cannot refresh the cache");
    const std::uint32_t cacheWrapStart=std::numeric_limits<std::uint32_t>::max()-100;
    check(positionCache.remember(cachedPosition,cacheWrapStart),"cache accepts a tick-wrap sample");
    check(positionCache.read(399,&heldPosition),"cache grace survives an unsigned tick wrap");
    check(!positionCache.read(400,&heldPosition),"cache expires correctly after a tick wrap");
    positionCache.reset();
    check(!positionCache.read(0,&heldPosition),"reset clears the native position cache");

    CancerAscent cancelJetStart;
    check(cancelJetStart.begin(2,2,ascentStart,4000),"jet-start cancellation case begins");
    cancelJetStart.update(ascentStart,4000);
    cancelJetStart.update(ascentStart,4180);
    cancelJetStart.update(airborne,4300);
    input=cancelJetStart.update(airborne,4301);
    check(input.jetpack && cancelJetStart.phase==CancerAscent::Phase::JetPulse,"jet-start cancellation begins with E down");
    cancelJetStart.cancel(4350);
    input=cancelJetStart.update(airborne,4350);
    check(input.active && input.jetpack && cancelJetStart.phase==CancerAscent::Phase::AbortJetFinishOn,"cancel during E-on pulse preserves its press edge");
    input=cancelJetStart.update(airborne,4501);
    check(input.active && !input.jetpack && cancelJetStart.phase==CancerAscent::Phase::AbortJetGap,"first E press is released before abort toggle gap");
    input=cancelJetStart.update(airborne,4580);
    check(input.active && !input.jetpack && cancelJetStart.phase==CancerAscent::Phase::AbortJetGap,"abort toggle gap stays released");
    input=cancelJetStart.update(airborne,4581);
    check(input.active && input.jetpack && cancelJetStart.phase==CancerAscent::Phase::AbortJetRelease,"abort issues a distinct second E press to undo jetpack toggle");
    input=cancelJetStart.update(airborne,4780);
    check(input.active && input.jetpack,"abort second E press remains bounded");
    input=cancelJetStart.update(airborne,4781);
    check(input.failed && !input.active && !input.jetpack && !input.jump && !input.forward,"abort ends with every movement key released");

    CancerAscent cancelAscend;
    check(cancelAscend.begin(2,2,ascentStart,5000),"ascent cancellation case begins");
    cancelAscend.update(ascentStart,5000);cancelAscend.update(ascentStart,5180);
    cancelAscend.update(airborne,5300);cancelAscend.update(airborne,5301);
    input=cancelAscend.update(airborne,5501);
    check(input.active && !input.jetpack && cancelAscend.phase==CancerAscent::Phase::Ascend,"jetpack toggle stays active while E key is released");
    cancelAscend.cancel(5600);
    input=cancelAscend.update(airborne,5600);
    check(input.active && input.jetpack && cancelAscend.phase==CancerAscent::Phase::AbortJetRelease,"cancel during ascent sends E press to switch flight off");
    input=cancelAscend.update(airborne,5799);
    check(input.active && input.jetpack,"cancel E-off press is held through its pulse");
    input=cancelAscend.update(airborne,5800);
    check(input.failed && !input.jetpack && !input.jump && !input.forward,"cancel during ascent releases E after toggling flight off");

    CancerAscent cancelJetRelease;
    check(cancelJetRelease.begin(2,2,ascentStart,6000),"jet-release cancellation case begins");
    cancelJetRelease.update(ascentStart,6000);cancelJetRelease.update(ascentStart,6180);
    cancelJetRelease.update(airborne,6300);cancelJetRelease.update(airborne,6301);
    cancelJetRelease.update(airborne,6501);
    input=cancelJetRelease.update(nearTop,6600);
    check(input.jetpack && cancelJetRelease.phase==CancerAscent::Phase::JetRelease,"normal landing begins with E down to switch flight off");
    input=cancelJetRelease.update({std::numeric_limits<float>::quiet_NaN(),0,0},6650);
    check(input.active && input.jetpack && cancelJetRelease.phase==CancerAscent::Phase::AbortJetFinishOff,"invalid route sample preserves an in-flight E release press");
    bool resetPending=true;
    if(resetPending && !cancelJetRelease.needsRelease()){cancelJetRelease.reset();resetPending=false;}
    check(resetPending && cancelJetRelease.needsRelease() && cancelJetRelease.engaged(),"route reset remains pending while the cancelled JetRelease still holds E");
    input=cancelJetRelease.update(nearTop,6800);
    check(input.failed && !input.jetpack && !input.jump && !input.forward,"cancel during normal E-off pulse does not re-press or leave E held");
    check(!cancelJetRelease.needsRelease(),"sampled E key-up permits the pending route reset");
    if(resetPending && !cancelJetRelease.needsRelease()){cancelJetRelease.reset();resetPending=false;}
    check(!resetPending && !cancelJetRelease.engaged() && cancelJetRelease.phase==CancerAscent::Phase::Idle,"route resets only after the cancelled JetRelease key-up sample");
    const Point pickupLaunch={171.070f,1.999f,-214.728f};
    const Point upperPickup={171.460f,5.900f,-214.380f};
    NativePickupAscent pickupAscent;
    Point lowPickup=pickupLaunch;lowPickup.y+=2.0f;
    check(!pickupAscent.begin(pickupLaunch,lowPickup,1000),"small height differences keep the ordinary walking route");
    Point distantPickup=upperPickup;distantPickup.x+=7.0f;
    check(!pickupAscent.begin(pickupLaunch,distantPickup,1000),"vertical traversal is limited to a nearby native pickup");
    check(pickupAscent.begin(pickupLaunch,upperPickup,1000),"nearby high pickup starts an input-only ascent");
    auto pickupInput=pickupAscent.update(pickupLaunch,1000);
    check(pickupInput.active&&pickupInput.jump&&pickupInput.forward&&!pickupInput.jetpack,
          "pickup ascent begins with a bounded native jump");
    pickupInput=pickupAscent.update(pickupLaunch,1180);
    check(pickupInput.active&&!pickupInput.jump&&pickupInput.forward&&pickupAscent.phase==NativePickupAscent::Phase::JumpObserve,
          "jump releases before native lift observation");
    Point pickupAirborne=pickupLaunch;pickupAirborne.y+=0.5f;
    pickupInput=pickupAscent.update(pickupAirborne,1300);
    check(pickupInput.active&&!pickupInput.jetpack&&pickupAscent.phase==NativePickupAscent::Phase::JetPulse,
          "native lift is observed before the jetpack toggle");
    pickupInput=pickupAscent.update(pickupAirborne,1301);
    check(pickupInput.active&&pickupInput.jetpack&&pickupInput.forward,
          "high pickup ascent presses the native jetpack binding");
    pickupInput=pickupAscent.update(pickupAirborne,1501);
    check(pickupInput.active&&!pickupInput.jetpack&&pickupAscent.phase==NativePickupAscent::Phase::Ascend,
          "jetpack toggle is released while native flight continues");
    Point pickupNearTop=upperPickup;pickupNearTop.y-=0.5f;
    pickupInput=pickupAscent.update(pickupNearTop,1600);
    check(pickupInput.active&&pickupInput.jetpack&&!pickupInput.forward&&
          pickupAscent.phase==NativePickupAscent::Phase::JetRelease,
          "reaching the observed upper pickup height requests a bounded flight release");
    pickupInput=pickupAscent.update(pickupNearTop,1800);
    check(pickupInput.active&&!pickupInput.jetpack&&pickupAscent.phase==NativePickupAscent::Phase::Landing,
          "flight toggle is released before native landing confirmation");
    pickupInput=pickupAscent.update(upperPickup,1801);
    check(pickupInput.complete&&!pickupInput.active&&pickupAscent.phase==NativePickupAscent::Phase::Complete,
          "native pickup position completes the ascent without a position write");

    NativePickupAscent noLiftPickup;
    check(noLiftPickup.begin(pickupLaunch,upperPickup,2000),"no-lift case begins at a valid pickup");
    noLiftPickup.update(pickupLaunch,2000);noLiftPickup.update(pickupLaunch,2180);
    pickupInput=noLiftPickup.update(pickupLaunch,2980);
    check(pickupInput.active&&pickupInput.jump&&noLiftPickup.jumpAttempts==2,
          "failed native jump permits one bounded retry");
    noLiftPickup.update(pickupLaunch,3160);
    pickupInput=noLiftPickup.update(pickupLaunch,3960);
    check(pickupInput.failed&&!pickupInput.active&&!pickupInput.jetpack&&!noLiftPickup.needsInput(),
          "repeated no-lift failure ends on a released native input sample");
    noLiftPickup.update(pickupLaunch,3961);
    check(!noLiftPickup.needsInput(),"failed ascent consumes its final key-up sample");

    NativePickupAscent abortPickup;
    check(abortPickup.begin(pickupLaunch,upperPickup,4000),"abort case begins at a valid pickup");
    abortPickup.update(pickupLaunch,4000);abortPickup.update(pickupLaunch,4180);
    abortPickup.update(pickupAirborne,4300);abortPickup.update(pickupAirborne,4301);
    abortPickup.update(pickupAirborne,4501);abortPickup.fail(4550);
    pickupInput=abortPickup.update(pickupAirborne,4550);
    check(pickupInput.active&&pickupInput.jetpack&&abortPickup.phase==NativePickupAscent::Phase::AbortJetRelease,
          "stalled ascent requests a separate native jetpack-off edge");
    pickupInput=abortPickup.update(pickupAirborne,4750);
    check(pickupInput.failed&&!pickupInput.active&&!pickupInput.jump&&!pickupInput.jetpack&&!pickupInput.forward&&
          !abortPickup.needsRelease(),"aborted ascent releases flight and every movement key");

    std::printf("%u walking route checks passed\n",checks);
}
