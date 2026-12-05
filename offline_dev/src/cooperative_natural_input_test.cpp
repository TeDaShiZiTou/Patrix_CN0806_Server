#include "cooperative_natural_input.h"
#include "cooperative_pve_trace.h"
#include "cooperative_visibility.h"
#include "cooperative_navigation.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace reborn::cooperativeqa;
using namespace reborn;
static unsigned checks=0;
static void check(bool value,const char* label){++checks;if(!value){std::fprintf(stderr,"FAILED %s\n",label);std::exit(1);}}
int main(int argc,char** argv){
    check(!requiresVerticalCombatRoute({0,4,0},{8,6.99f,8}),"sub-three-metre height differences retain the direct combat approach");
    check(requiresVerticalCombatRoute({0,4,0},{8,7,8}),"the three-metre layer boundary requires a route before combat movement");
    check(allowUnroutedCombatApproach({0,4,0},{8,6.99f,8},false),"same-layer combat may continue when no graph route is needed");
    check(!allowUnroutedCombatApproach({0,4,0},{8,7,8},false),"an unrouteable vertical combat target cannot pull the actor off its layer");
    check(allowUnroutedCombatApproach({0,4,0},{8,7,8},true),"a validated native graph route permits vertical combat approach");
    Point invalidLayer={0,NAN,0};
    check(requiresVerticalCombatRoute({0,4,0},invalidLayer)&&!allowUnroutedCombatApproach({0,4,0},invalidLayer,true),
          "invalid height observations fail closed for vertical combat routing");
    check(combatTargetLayerPriorityPenalty({0,4,0},{20,5,0})==0&&
          combatTargetLayerPriorityPenalty({0,4,0},{20,7,0})==1.0e8f,
          "combat target scoring prefers an available same-layer enemy before a disconnected floor");
    CollisionTriangle floorMesh[]={{{-4,0,-4},{-4,0,4},{4,0,4}},{{-4,0,-4},{4,0,4},{4,0,-4}}};
    float floorHeight=99;
    check(supportedHeight({},floorMesh,2,floorHeight)&&floorHeight==0,"upward collision surfaces support the observed player foot");
    check(!supportedHeight({5,0,0},floorMesh,2,floorHeight),"a position beyond the mesh boundary has no floor");
    CollisionTriangle ceiling={{-4,0,-4},{4,0,4},{-4,0,4}};
    check(!supportedHeight({},&ceiling,1,floorHeight),"an underside cannot become a traversable floor");
    check(!supportedHeight({0,3,0},floorMesh,2,floorHeight),"a remote floor below the player does not imply a safe next step");
    check(supportedMovement({}, {0,0,1},floorMesh,2),"supported forward movement retains a full body margin");
    check(!supportedMovement({0,0,3.4f},{0,0,1},floorMesh,2),"forward movement toward an open map boundary is rejected");
    check(!supportedMovement({3.8f,0,0},{0,0,1},floorMesh,2),"the side of the body cannot hang over an open edge");
    CollisionTriangle evasionFloor[]={{{-20,0,-20},{-20,0,20},{20,0,20}},{{-20,0,-20},{20,0,20},{20,0,-20}}};
    check(supportedEvasion({}, {0,0,1},evasionFloor,2),"the full native E corridor has continuous floor and body margins");
    check(supportedMovement({}, {0,0,1},floorMesh,2)&&!supportedEvasion({}, {0,0,1},floorMesh,2),
          "a safe walking interval cannot authorize a longer E movement across a map edge");
    check(!supportedEvasion({19.7f,0,0}, {0,0,1},evasionFloor,2),"native E rejects a corridor whose body margin hangs over the edge");
    check(!supportedEvasion({0,1,0}, {0,0,1},evasionFloor,2),"native E is withheld while the actor has no nearby grounded foot");
    check(!supportedEvasion({}, {},evasionFloor,2)&&!supportedEvasion({}, {0,0,2},evasionFloor,2),
          "idle and unnormalized input cannot authorize an evasive movement");
    check(!supportedEvasion({}, {0,0,1},evasionFloor,2,NAN)&&!supportedEvasion({}, {0,0,1},evasionFloor,2,13.f),
          "nonfinite and excessive E corridor bounds are rejected");
    CollisionTriangle evasionGap[]={{{-4,0,-4},{-4,0,3},{4,0,3}},{{-4,0,-4},{4,0,3},{4,0,-4}},
                                    {{-4,0,4},{-4,0,12},{4,0,12}},{{-4,0,4},{4,0,12},{4,0,4}}};
    check(!supportedEvasion({}, {0,0,1},evasionGap,4),"native E cannot skip an intermediate hole merely because the endpoint has a floor");
    CollisionTriangle wideningEvasion[]={{{-.35f,0,-1},{-.35f,0,0},{.35f,0,0}},{{-.35f,0,-1},{.35f,0,0},{.35f,0,-1}},
        {{-.35f,0,0},{-5,0,8.6f},{5,0,8.6f}},{{-.35f,0,0},{5,0,8.6f},{.35f,0,0}}};
    check(supportedHeight({},wideningEvasion,4,floorHeight)&&!supportedEvasion({}, {0,0,1},wideningEvasion,4),
          "a widening future corridor cannot authorize an unsupported starting body");
    check(supportedEvasion({0,0,.75f}, {0,0,1},wideningEvasion,4,6),
          "a later fully supported position can authorize movement through the same widening floor");
    CollisionTriangle boundedEvasion[]={{{-4,0,-2},{-4,0,8.6f},{4,0,8.6f}},{{-4,0,-2},{4,0,8.6f},{4,0,-2}}};
    auto fixedEvasion=planEvasionCorridor({}, {0,0,1},boundedEvasion,2);float remainingEvasion=0;
    check(fixedEvasion.valid,"a bounded floor can authorize the original complete eight-metre plan");
    check(!supportedEvasion({0,0,1.25f},{0,0,1},boundedEvasion,2)&&
          supportedRemainingEvasion(fixedEvasion,{0,0,1.25f},{0,0,1},boundedEvasion,2,remainingEvasion)&&
          std::fabs(remainingEvasion-6.75f)<.001f,
          "forward progress checks the original remaining corridor instead of moving its endpoint beyond the floor");
    check(!supportedRemainingEvasion(fixedEvasion,{0,0,8},{0,0,1},boundedEvasion,2,remainingEvasion),
          "reaching the planned endpoint cannot authorize another native movement interval");
    check(!supportedRemainingEvasion(fixedEvasion,{.6f,0,1},{0,0,1},evasionFloor,2,remainingEvasion)&&
          !supportedRemainingEvasion(fixedEvasion,{0,0,-.6f},{0,0,1},evasionFloor,2,remainingEvasion),
          "drift outside the original body corridor cancels movement even on a broad floor");
    check(!supportedRemainingEvasion(fixedEvasion,{0,0,1},{1,0,0},evasionFloor,2,remainingEvasion)&&
          !supportedRemainingEvasion(fixedEvasion,{0,0,1},{0,0,-1},evasionFloor,2,remainingEvasion),
          "a camera turn or reversed direction cannot reuse an unrelated movement plan");
    check(!supportedRemainingEvasion(fixedEvasion,{0,1,1},{0,0,1},boundedEvasion,2,remainingEvasion)&&
          !supportedRemainingEvasion(fixedEvasion,{0,0,1},{0,0,1},nullptr,0,remainingEvasion),
          "remaining movement still requires an observed nearby foot and collision geometry");
    check(!supportedRemainingEvasion(fixedEvasion,{0,0,1},{0,0,1},evasionGap,4,remainingEvasion),
          "a stored plan cannot hide an intermediate hole during a remaining-corridor check");
    CollisionTriangle closedEvasion[]={boundedEvasion[0],boundedEvasion[1],
        {{-4,0,4},{-4,3,4},{4,3,4}},{{-4,0,4},{4,3,4},{4,0,4}}};
    check(!supportedRemainingEvasion(fixedEvasion,{0,0,1},{0,0,1},closedEvasion,4,remainingEvasion)&&
          !planEvasionCorridor({}, {0,0,1},closedEvasion,4).valid,
          "body-height walls reject both a new plan and its actual remaining path");
    check(!planEvasionCorridor({}, {0,0,1},boundedEvasion,2,NAN).valid&&
          !supportedRemainingEvasion({}, {},{0,0,1},boundedEvasion,2,remainingEvasion),
          "invalid corridor plans never authorize native directional input");
    CollisionTriangle narrowEvasion[]={{{-.75f,0,-2},{-.75f,0,10},{.75f,0,10}},
                                      {{-.75f,0,-2},{.75f,0,10},{.75f,0,-2}}};
    check(supportedEvasion({}, {0,0,1},narrowEvasion,2)&&
          !planEvasionCorridor({}, {0,0,1},narrowEvasion,2).valid,
          "a nominally supported corridor cannot omit the already allowed native sideways slide");
    check(supportedRemainingEvasion(fixedEvasion,{.5f,0,1},{0,0,1},boundedEvasion,2,remainingEvasion)&&
          supportedRemainingEvasion(fixedEvasion,{-.5f,0,1},{0,0,1},boundedEvasion,2,remainingEvasion)&&
          !supportedRemainingEvasion(fixedEvasion,{.3f,0,1},{0,0,1},narrowEvasion,2,remainingEvasion),
          "planning reserves sideways travel without weakening actual remaining-body rejection");
    CollisionTriangle offsetWall[]={boundedEvasion[0],boundedEvasion[1],
        {{.2f,0,4},{.2f,3,4},{.6f,3,4}},{{.2f,0,4},{.6f,3,4},{.6f,0,4}}};
    check(!staticOccluded({}, {0,0,8},offsetWall,4)&&
          !planEvasionCorridor({}, {0,0,1},offsetWall,4).valid,
          "walls on a permitted translated path reject entry even when the nominal centre ray is clear");
    check(nativeParryMovementAction({-1,0,0})==11&&nativeParryMovementAction({1,0,0})==9&&
          nativeParryMovementAction({0,0,1})==13&&nativeParryMovementAction({0,0,-1})==12,
          "native Parry action IDs follow the reviewed movement component branches");
    check(nativeParryMovementAction({-1,0,1})==11&&nativeParryMovementAction({})==15&&nativeParryMovementAction({NAN,0,0})==-1,
          "native Parry direction retains X priority and distinguishes idle and invalid observations");
    Input nearbyThreat{};nearbyThreat.valid=true;nearbyThreat.target=0;nearbyThreat.distance=10;
    const NativeGroundQuery grounded{true,0,0};
    check(automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,10,-1,0,grounded),"a nearby observed target can begin an input-only evasive episode");
    check(!automaticEvasionEligible(nearbyThreat,0,0,0,0,36,0,10,-1,0,grounded)&&
          !automaticEvasionEligible(nearbyThreat,50,1,0,0,15,0,10,-1,0,grounded)&&
          !automaticEvasionEligible(nearbyThreat,50,0,0,0,14,0,10,-1,0,grounded),"dead players and native Special transitions cannot begin a second evasive episode");
    check(!automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,10,8,0,grounded)&&
          automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,14,8,0,grounded),"automatic evasion uses elapsed native time rather than wall-clock windows");
    check(nativeFlatEvasionReady(grounded)&&!nativeFlatEvasionReady({true,128,0}),
          "the original byte-sized query rejects all nonzero AL values that select the state4 branch");
    check(!nativeFlatEvasionReady({})&&!nativeFlatEvasionReady({false,0,0})&&
          !nativeFlatEvasionReady({true,1,0})&&!nativeFlatEvasionReady({true,0,1})&&!nativeFlatEvasionReady({true,1,1}),
          "unknown, airborne and blocked native ground branches cannot authorize flat evasion");
    check(!automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,10,-1,0,{})&&
          !automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,10,-1,0,{true,1,0})&&
          !automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,10,-1,0,{true,0,1}),
          "an observed threat and a nearby floor cannot bypass the native ground gate");
    check(settledAutomaticEvasion(true,{}, {},0,0,grounded),"a grounded neutral sample can accumulate preparation stability");
    const Point falling0={-9.8366f,9.4191f,-31.8880f},falling1={-9.8366f,9.3086f,-31.8880f},falling2={-9.8366f,9.0983f,-31.8880f};
    check(horizontalSquared(falling0,falling1)==0&&horizontalSquared(falling1,falling2)==0&&
          !settledAutomaticEvasion(true,falling1,falling0,0,0,grounded)&&
          !settledAutomaticEvasion(true,falling2,falling1,0,0,grounded),
          "the observed seat3 falling preparation cannot accumulate stability despite unchanged X and Z");
    check(!settledAutomaticEvasion(true,{0,.021f,0},{},0,0,grounded)&&
          !settledAutomaticEvasion(true,{.015f,.015f,0},{},0,0,grounded),
          "vertical motion and combined three-dimensional displacement share the original two-centimetre bound");
    check(settledAutomaticEvasion(true,{0,.019f,0},{},.001f,-.001f,grounded)&&
          !settledAutomaticEvasion(true,{}, {},.0011f,0,grounded)&&
          !settledAutomaticEvasion(true,{}, {},0,-.0011f,grounded),
          "small grounded position noise preserves the original neutral-movement thresholds");
    check(!settledAutomaticEvasion(false,{}, {},0,0,grounded)&&
          !settledAutomaticEvasion(true,{0,NAN,0},{},0,0,grounded)&&
          !settledAutomaticEvasion(true,{}, {0,0,NAN},0,0,grounded)&&
          !settledAutomaticEvasion(true,{}, {},NAN,0,grounded),
          "missing and nonfinite preparation observations cannot authorize E");
    check(!settledAutomaticEvasion(true,{}, {},0,0,{})&&
          !settledAutomaticEvasion(true,{}, {},0,0,{true,1,0})&&
          !settledAutomaticEvasion(true,{}, {},0,0,{true,0,1}),
          "still positions do not accumulate preparation samples while the original flat branch is unavailable");
    nearbyThreat.resupply=true;check(!automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,10,-1,0,grounded),"medical and ammunition navigation retain their ordinary native inputs");
    nearbyThreat.resupply=false;nearbyThreat.navigating=true;
    check(!automaticEvasionEligible(nearbyThreat,50,0,0,0,36,0,10,-1,0,grounded),"path traversal is not interrupted by an automatic evasive episode");
    auto automaticLeft=supportedAutomaticEvasion({},0,evasionFloor,2,true);
    auto automaticRight=supportedAutomaticEvasion({},0,evasionFloor,2,false);
    check(automaticLeft.valid&&automaticLeft.left&&!automaticLeft.right&&!automaticLeft.forward&&!automaticLeft.backward&&
          automaticRight.valid&&automaticRight.right&&!automaticRight.left,"automatic evasion selects exactly one supported lateral direction");
    check(!supportedAutomaticEvasion({},0,floorMesh,2,true).valid&&
          !supportedAutomaticEvasion({},0,nullptr,0,true).valid,"walking-only floors and missing geometry cannot authorize an automatic evasive corridor");
    CollisionTriangle blockedEvasion[]={evasionFloor[0],evasionFloor[1],
        {{-.8f,0,-20},{-.8f,3,-20},{-.8f,3,20}},{{-.8f,0,-20},{-.8f,3,20},{-.8f,0,20}}};
    auto clearSide=supportedAutomaticEvasion({},0,blockedEvasion,4,true);
    check(clearSide.valid&&clearSide.right&&!clearSide.left,"a body-height wall rejects the preferred side before delivering any Special input");
    Input cliffInput{};cliffInput.valid=true;cliffInput.forward=true;cliffInput.fire=true;cliffInput.mouseX=17;
    auto safeForward=guardSupportedMovement(cliffInput,{},0,floorMesh,2);
    check(safeForward.forward&&!safeForward.groundClipped,"the floor guard leaves supported native input unchanged");
    auto stopAtCliff=guardSupportedMovement(cliffInput,{0,0,3.4f},0,floorMesh,2);
    check(stopAtCliff.groundClipped&&!stopAtCliff.forward&&
          supportedMovement({0,0,3.4f},nativeMovementDirection(stopAtCliff,0),floorMesh,2)&&
          stopAtCliff.fire&&stopAtCliff.mouseX==17,
          "an unsafe approach selects supported native travel while preserving aim and trigger");
    auto reverseAtCliff=guardSupportedMovement(cliffInput,{0,0,3.9f},0,floorMesh,2);
    check(reverseAtCliff.groundClipped&&reverseAtCliff.backward&&!reverseAtCliff.forward&&
          supportedMovement({0,0,3.9f},nativeMovementDirection(reverseAtCliff,0),floorMesh,2),
          "an open edge permits inward travel when every forward or sideways option lacks support");
    auto noFloor=guardSupportedMovement(cliffInput,{0,-3,3.9f},0,floorMesh,2);
    check(noFloor.groundClipped&&!noFloor.forward&&!noFloor.backward&&!noFloor.left&&!noFloor.right,
          "an actor already below the floor receives no fabricated escape direction");
    cliffInput.right=true;
    auto turnFromCliff=guardSupportedMovement(cliffInput,{3.5f,0,0},0,floorMesh,2);
    check(turnFromCliff.groundClipped&&turnFromCliff.forward&&!turnFromCliff.right&&!turnFromCliff.left,
          "a diagonal that leaves the floor is reduced to its supported forward direction");
    check(guardSupportedMovement(cliffInput,{},0,nullptr,0).groundClipped,"missing floor geometry cannot authorize movement into a void");
    CollisionTriangle rampMesh[]={{{-4,-.8f,-4},{-4,.8f,4},{4,.8f,4}},{{-4,-.8f,-4},{4,.8f,4},{4,-.8f,-4}}};
    check(supportedMovement({}, {0,0,1},rampMesh,2),"the floor guard preserves supported uphill native movement");
    check(supportedMovement({}, {0,0,-1},rampMesh,2),"the floor guard preserves supported downhill native movement");
    NavigationGraph detour;detour.spacing=.75f;
    detour.nodes={{{0,0,0},0,1},{{0,0,1.5f},1,2},{{1.5f,0,1.5f},3,2},
                  {{3,0,1.5f},5,2},{{3,0,0},7,1},{{3,5,0},8,0}};
    detour.edges={1,0,2,1,3,2,4,3};
    auto aroundWall=navigationRoute(detour,{0,0,0},{3,0,0});
    check(aroundWall==std::vector<std::uint32_t>({0,1,2,3,4}),"path search retains a real detour around an absent direct edge");
    check(navigationRoute(detour,{0,0,0},{3,5,0}).empty(),"disconnected vertical layers cannot be joined by a horizontal shortcut");
    check(nearestNavigationNode(detour,{3,5,0})==5,"graph attachment respects the observed floor height");
    check(nearestNavigationNode(detour,{100,0,0})==0xffffffffu,"an unsupported position does not snap across the map");
    check(navigationRoute(detour,{0,0,0},{3,2.5f,0}).empty(),"an unreachable goal height does not select an unrelated floor");
    NavigationState walkingPath;Point waypoint{};
    check(navigationWaypoint(detour,{0,0,0},{3,0,0},100,walkingPath,waypoint)&&
          waypoint.x==0&&waypoint.z==1.5f,"the first detour corner is preserved instead of cutting toward the enemy");
    check(navigationWaypoint(detour,{0,0,1.5f},{3,0,0},200,walkingPath,waypoint)&&
          waypoint.x==3.f&&waypoint.z==1.5f,"the path turns only after the corner is actually reached and merges its straight run");
    check(walkingPath.cursor==3,"the committed cursor identifies the selected straight-run waypoint");
    check(navigationWaypoint(detour,{3,0,1.5f},{3,0,0},300,walkingPath,waypoint)&&
          waypoint.x==3&&waypoint.z==0&&walkingPath.cursor==4,
          "reaching a lookahead advances around the next corner without returning to a skipped point");
    check(!navigationWaypoint(detour,{3,0,0},{3,0,0},400,walkingPath,waypoint),
          "arrival completes a path whose intermediate straight-run points were skipped");
    NavigationGraph straight;straight.nodes={{{0,0,0},0,1},{{0,0,.75f},1,2},
        {{0,0,1.5f},3,2},{{0,0,2.25f},5,2},{{0,0,3.f},7,1}};
    straight.edges={1,0,2,1,3,2,4,3};
    NavigationState straightPath;Point straightPoint{};
    check(navigationWaypoint(straight,{}, {0,0,3},100,straightPath,straightPoint)&&
          straightPoint.z==3&&straightPath.cursor==4,
          "a straight route commits its bounded lookahead rather than leaving the cursor behind");
    check(!navigationWaypoint(straight,{.133f,0,2.869f},{0,0,3},200,straightPath,straightPoint),
          "the observed sub-twenty-centimetre arrival cannot idle on an old intermediate cursor");
    NavigationState wrapPath;
    navigationWaypoint(detour,{0,0,0},{3,0,0},0xffffff00u,wrapPath,waypoint);
    check(navigationWaypoint(detour,{0,0,0},{3,5,0},600,wrapPath,waypoint)==false&&wrapPath.path.empty(),
          "a changed goal replans correctly across monotonic tick wrap");
    Input navInput{};navInput.valid=true;navInput.target=7;navInput.fire=true;navInput.reload=true;navInput.mouseX=12;
    auto forwardNav=moveTowardWaypoint(navInput,{},0,{0,0,2});
    check(forwardNav.navigating&&forwardNav.forward&&!forwardNav.backward&&!forwardNav.left&&!forwardNav.right,
          "a forward path point selects the native forward key");
    auto rightNav=moveTowardWaypoint(navInput,{},0,{2,0,0});
    check(rightNav.right&&!rightNav.left&&!rightNav.forward&&!rightNav.backward&&rightNav.fire&&
          rightNav.reload&&rightNav.mouseX==12&&rightNav.target==7,"path steering preserves combat observations while strafing toward the point");
    auto reverseNav=moveTowardWaypoint(navInput,{},180,{0,0,2});
    check(reverseNav.backward&&!reverseNav.forward,"path movement uses the observed camera yaw");
    auto diagonalNav=moveTowardWaypoint(navInput,{},0,{-2,0,2});
    check(diagonalNav.forward&&diagonalNav.left&&!diagonalNav.right&&!diagonalNav.backward,
          "a diagonal path point never generates contradictory keys");
    check(!moveTowardWaypoint(navInput,{},0,{}).forward,"a reached path point does not keep pressing forward");
    CollisionTriangle wall{{-2,0,5},{2,0,5},{0,4,5}};
    check(segmentIntersects({0,1,0},{0,1,10},wall),"a static wall blocks a segment through its interior");
    check(segmentIntersects({0,1,10},{0,1,0},wall),"static obstruction is independent of triangle facing");
    check(!segmentIntersects({0,5,0},{0,5,10},wall),"a ray above the wall remains clear");
    check(!segmentIntersects({0,1,0},{0,1,4},wall),"geometry beyond the target cannot occlude it");
    check(!segmentIntersects({0,1,6},{0,1,10},wall),"geometry behind the origin cannot occlude it");
    check(!segmentIntersects({0,1,0},{1,1,0},wall),"parallel segments do not invent a static intersection");
    check(!segmentIntersects({0,1,5},{0,1,10},wall),"origin contact does not hide the segment beyond it");
    check(!segmentIntersects({0,1,0},{0,1,5},wall),"target endpoint contact is excluded from intervening obstruction");
    check(!segmentIntersects({0,1,0},{0,1,10},{{0,0,5},{0,0,5},{0,0,5}}),"degenerate mesh triangles cannot invent walls");
    check(staticOccluded({0,0,0},{0,0,10},&wall,1),"visibility uses the same body-height aim segment as natural input");
    check(!staticOccluded({0,5,0},{0,5,10},&wall,1),"visibility preserves clear elevated aim lines");
    check(staticOccluded({}, {},nullptr,0),"missing static geometry fails closed");
    Target occlusionTargets[]={{1,{0,.2f,8},100,true},{2,{0,.2f,16},100,false}};
    check(nearestCombatTarget({},occlusionTargets,2)->id==2,"a clear enemy takes priority over a nearer occluded one");
    occlusionTargets[1].staticOccluded=true;
    check(nearestCombatTarget({},occlusionTargets,2)->id==1,"all-occluded targets retain a real nearest movement goal");
    occlusionTargets[0].health=0;
    check(nearestCombatTarget({},occlusionTargets,2)->id==2,"occlusion fallback still excludes dead targets");
    check(!nearestCombatTarget({},nullptr,2),"missing enemy observations cannot generate a target");
    Target towerTargets[]={{1,{3,0,4},100,false},{2,{0,0,19},100,false},{3,{1,0,25},100,false}};
    TowerThreat liveTower[]={{{0,0,30},10000}};
    check(nearestTowerThreat({},towerTargets,3,liveTower,1,12,36)->id==3,
          "the nearest clear same-layer enemy beside a live tower outranks a nearer ordinary enemy");
    towerTargets[2].staticOccluded=true;
    check(nearestTowerThreat({},towerTargets,3,liveTower,1,12,36)->id==2,
          "a blocked tower-side enemy is skipped while another clear threat remains");
    towerTargets[1].staticOccluded=true;
    check(!nearestTowerThreat({},towerTargets,3,liveTower,1,12,36),
          "tower-threat selection fails closed when every tower-side target is blocked");
    towerTargets[1].staticOccluded=false;
    liveTower[0].health=0;
    check(!nearestTowerThreat({},towerTargets,3,liveTower,1,12,36),
          "destroyed towers do not attract threat-priority targets");
    liveTower[0].health=10000;
    towerTargets[1].health=0;
    check(!nearestTowerThreat({},towerTargets,3,liveTower,1,12,36),
          "dead enemies do not qualify as tower threats");
    towerTargets[1].health=100;
    towerTargets[1].position.y=3;
    check(!nearestTowerThreat({},towerTargets,3,liveTower,1,12,36),
          "tower-threat selection requires the same native floor band");
    towerTargets[1].position.y=0;
    towerTargets[1].position.z=42;
    check(!nearestTowerThreat({},towerTargets,3,liveTower,1,12,36),
          "tower-threat selection stays within the requested firearm range");
    towerTargets[1].position.z=18;
    check(nearestTowerThreat({},towerTargets,3,liveTower,1,12,36)->id==2,
          "tower-threat and firearm range boundaries are inclusive");
    check(!nearestTowerThreat({},towerTargets,3,nullptr,1,12,36),
          "missing tower observations cannot enable threat priority");
    check(!nearestTowerThreat({},towerTargets,3,liveTower,1,NAN,36)&&
          !nearestTowerThreat({},towerTargets,3,liveTower,1,12,-1),
          "invalid threat radii fail closed");
    Target wallEnemy{3,{0,.2f,12},100,true};
    Input blockedAim=aimAndMove({},0,0,.1f,&wallEnemy,{12,48,6},300,false);
    check(blockedAim.valid&&blockedAim.staticOccluded&&blockedAim.forward&&!blockedAim.backward&&
          !blockedAim.left&&!blockedAim.right&&!blockedAim.fire,"an occluded firearm approaches rather than circling and firing through a wall");
    Input blockedReload=aimAndMove({},0,0,.1f,&wallEnemy,{0,48,6},0,false);
    check(blockedReload.reload&&!blockedReload.fire&&blockedReload.forward,"occlusion suppresses blind firing while preserving native reload input");
    wallEnemy.position.z=1.5f;
    check(!aimAndMove({},0,0,.1f,&wallEnemy,{48,144,20},300,false).fire,"a nearby occluded enemy cannot trigger melee through geometry");
    MovementRecovery occludedRecovery{};wallEnemy.position.z=12;
    recoverStalledMovement(blockedAim,{},100,occludedRecovery,true);
    Input blockedEscape=recoverStalledMovement(blockedAim,{},450,occludedRecovery,true);
    check(blockedEscape.recovery&&blockedEscape.right&&!blockedEscape.forward&&!blockedEscape.fire,"blocked combat uses the bounded native corner escape without blind fire");
    cooperativetrace::AttackInputState attackTrace{};
    check(!cooperativetrace::attackTransitionNeeded(attackTrace,false),"idle attack state has no synthetic release edge");
    check(cooperativetrace::attackTransitionNeeded(attackTrace,true),"attack press creates one input edge");
    cooperativetrace::observeAttackTransition(attackTrace,true,41,1000);
    check(!cooperativetrace::attackTransitionNeeded(attackTrace,true),"held attack input does not duplicate its press event");
    auto linkedAttack=cooperativetrace::recentAttackCandidate(attackTrace,true,1800,2500);
    check(linkedAttack.matched&&linkedAttack.event==41&&linkedAttack.ageMs==800,"same-seat callback retains a bounded near-time press candidate");
    check(!cooperativetrace::recentAttackCandidate(attackTrace,false,1800,2500).matched,"a different actor cannot inherit the local attack candidate");
    check(!cooperativetrace::recentAttackCandidate(attackTrace,true,3501,2500).matched,"expired input cannot be correlated to a later callback");
    check(cooperativetrace::attackTransitionNeeded(attackTrace,false),"attack release creates its own input edge");
    cooperativetrace::observeAttackTransition(attackTrace,false,42,1900);
    check(cooperativetrace::recentAttackCandidate(attackTrace,true,2000,2500).event==41,"release preserves the originating press ID for delayed callback analysis");
    cooperativetrace::AttackInputState wrappedAttack{};
    cooperativetrace::observeAttackTransition(wrappedAttack,true,7,0xfffffff0u);
    auto wrappedCandidate=cooperativetrace::recentAttackCandidate(wrappedAttack,true,0x20u,2500);
    check(wrappedCandidate.matched&&wrappedCandidate.ageMs==48,"attack candidate age is stable across DWORD tick rollover");
    WeaponSelectionState selection{};
    check(updateWeaponSelection(selection,1,0,1000),"an inactive desired slot requests one native selection pulse");
    check(selection.slot==1&&selection.lastRequestedSlot==1&&selection.selectUntil==1150&&selection.fireSuppressUntil==1500,
          "a new slot starts a bounded selection pulse and fire-settle window");
    check(weaponSelectionPulseActive(selection,1000)&&weaponSelectionPulseActive(selection,1149)&&
          !weaponSelectionPulseActive(selection,1150),"selection key pulse releases at its exact deadline");
    check(!updateWeaponSelection(selection,1,0,1499),"selection retries remain throttled before 500 milliseconds");
    check(updateWeaponSelection(selection,1,0,1500)&&selection.selectUntil==1650&&selection.fireSuppressUntil==1500,
          "an unacknowledged slot retries at the 500 millisecond boundary without extending a settled fire gate");
    check(!updateWeaponSelection(selection,1,1,1510)&&selection.selectUntil==0,
          "matching native active slot acknowledges selection and clears the pulse");
    Input switchingFire{};switchingFire.fire=true;
    suppressFireUntil(switchingFire,1499,selection.fireSuppressUntil);
    check(!switchingFire.fire,"newly selected weapon remains fire-suppressed until the settle deadline");
    switchingFire.fire=true;suppressFireUntil(switchingFire,1500,selection.fireSuppressUntil);
    check(switchingFire.fire,"fire becomes available at the exact settle deadline");
    check(updateWeaponSelection(selection,2,1,2000)&&selection.slot==2&&selection.lastRequestedSlot==2&&
          selection.fireSuppressUntil==2500,"changing the requested slot starts a fresh transition gate");
    clearWeaponSelectionPulse(selection,2100);
    check(selection.slot==-1&&selection.lastRequestedSlot==-1&&selection.selectUntil==0&&selection.fireSuppressUntil==2500,
          "clearing a transient selection keeps an active fire-suppression deadline");
    clearWeaponSelectionPulse(selection,2500);
    check(selection.fireSuppressUntil==0,"clearing after the suppression deadline removes stale transition state");
    WeaponSelectionState wrappedSelection{};
    check(updateWeaponSelection(wrappedSelection,0,1,0xffffff00u),"selection can begin near DWORD tick wrap");
    check(weaponSelectionPulseActive(wrappedSelection,0xffffff95u)&&
          !weaponSelectionPulseActive(wrappedSelection,0xffffff96u),"selection pulse deadline wraps across DWORD rollover");
    check(updateWeaponSelection(wrappedSelection,0,1,0x000000f4u),
          "the 500 millisecond selection retry remains exact across DWORD rollover");
    check(!updateWeaponSelection(wrappedSelection,0,0,0x000000f5u)&&wrappedSelection.selectUntil==0,
          "active-slot acknowledgement after rollover clears a retried pulse");
    Input suppression{};suppression.fire=true;
    suppressFireUntil(suppression,100,120);check(!suppression.fire,"weapon transition suppresses fire until the new weapon is stable");
    suppression.fire=true;suppressFireUntil(suppression,120,120);check(suppression.fire,"weapon transition suppression expires at its deadline");
    suppression.fire=true;suppressFireUntil(suppression,0xfffffffeu,3);check(!suppression.fire,"weapon transition deadline remains valid across tick wrap");
    suppression.fire=true;suppressFireUntil(suppression,3,3);check(suppression.fire,"wrapped suppression deadline expires correctly");
    Pickup supplies[]={
        {90,{0,0,4},8,true,-.01f},{2,{0,0,1},20,true,0},
        {3,{0,0,1},2,false,0},{4,{0,0,1},2,true,.01f},
        {5,{0,3,1},17,true,0},{6,{0,-3,1},8,true,0},
        {7,{0,0,std::numeric_limits<float>::quiet_NaN()},8,true,0},
        {0,{0,0,1},8,true,0},{8,{0,0,1},8,true,std::numeric_limits<float>::quiet_NaN()}};
    const Pickup* ammo=nearestAmmoPickup({},supplies,_countof(supplies));
    check(ammo&&ammo->id==90,"resupply ignores unsupported inactive cooling high and invalid native candidates");
    check(!nearestAmmoPickup({},nullptr,9)&&!nearestAmmoPickup({},supplies,0),
          "missing or empty native pickup observations cannot create a resupply goal");
    check(!nearestAmmoPickup({std::numeric_limits<float>::infinity(),0,0},supplies,_countof(supplies)),
          "invalid player position cannot select a native pickup");
    Pickup supplyTies[]={{12,{1,0,0},2,true,0},{11,{-1,0,0},8,true,0}};
    check(nearestAmmoPickup({},supplyTies,2)->id==11,"equal-distance pickup choice has stable identity ordering");
    Pickup nativeCoincident[]={{0x25b03fa0,{-.53582f,9.259511f,-6.118553f},8,true,-.074f},
                              {0x25f84970,{-.53f,9.25f,-6.11f},8,true,-.034f}};
    Point observedSupplyOrigin{8.068f,8.96f,-4.536f};
    check(nearestAmmoPickup(observedSupplyOrigin,nativeCoincident,2)->id==0x25f84970,
          "the captured render-distance choice reproduces the later resident pickup instance");
    check(nearestNativeAmmoPickup(observedSupplyOrigin,nativeCoincident,2)->id==0x25b03fa0,
          "the captured coincident supply preserves the first native collision object pointer");
    nativeCoincident[0].available=false;
    check(nearestNativeAmmoPickup(observedSupplyOrigin,nativeCoincident,2)->id==0x25f84970,
          "an unavailable coincident instance cannot hide the next real supply");
    nativeCoincident[0].available=true;nativeCoincident[0].position.x=-1.f;
    check(nearestNativeAmmoPickup(observedSupplyOrigin,nativeCoincident,2)->id==0x25f84970,
          "a distinct farther supply retains ordinary nearest-object choice");
    nativeCoincident[0].position={-.53582f,9.6f,-6.118553f};
    check(nearestNativeAmmoPickup(observedSupplyOrigin,nativeCoincident,2)->id==0x25f84970,
          "different pickup heights cannot become coincident native instances");
    check(!nearestNativeAmmoPickup({},nullptr,4)&&!nearestNativeAmmoPickup({},supplies,0),
          "missing native collection observations cannot manufacture a pickup pointer");
    Pickup sameFloor{15,{0,2.99f,1},17,true,0};
    check(nearestAmmoPickup({},&sameFloor,1)==&sameFloor,"pickup selection retains the strict native height eligibility band");
    for(int kind:{2,8,17}) {
        Pickup confirmedAmmo{90,{0,0,1},kind,true,0};
        check(nearestAmmoPickup({},&confirmedAmmo,1)==&confirmedAmmo,
              "each retail ammunition branch remains selectable");
    }
    for(int kind:{14,23}) {
        Pickup stateEffect{90,{0,0,1},kind,true,0};
        check(!nearestAmmoPickup({},&stateEffect,1),
              "a retail state effect cannot become an ammunition goal");
    }
    Pickup effectsAndAmmo[]={{14,{0,0,1},14,true,0},{90,{0,0,4},8,true,0},{23,{0,0,2},23,true,0}};
    const Pickup* genuineAmmo=nearestAmmoPickup({},effectsAndAmmo,3);
    check(genuineAmmo&&genuineAmmo->id==90,"closer state effects cannot override a genuine ammunition goal");
    Input resupply=approachAmmoPickup({},0,0,.1f,ammo);
    check(resupply.valid&&resupply.resupply&&resupply.pickup==90&&resupply.target==0xffffffffu&&
          resupply.targetPosition.z==4&&resupply.forward&&!resupply.fire&&!resupply.reload,
          "an empty firearm approaches a real pickup through movement without fabricating an enemy or attack");
    check(resupply.horizontalDistance==4&&resupply.yawError==0&&resupply.mouseX==0,
          "resupply movement uses observed pickup geometry and normal relative mouse input");
    Input pickupArrived=approachAmmoPickup({0,0,3.8f},0,0,.1f,ammo);
    check(pickupArrived.valid&&!pickupArrived.forward&&!pickupArrived.backward&&!pickupArrived.left&&!pickupArrived.right,
          "native pickup arrival releases movement inside the bounded goal radius");
    Input pickupTurn=approachAmmoPickup({},-90,20,.1f,ammo);
    check(pickupTurn.right&&!pickupTurn.forward&&pickupTurn.mouseX==96&&pickupTurn.mouseY==-96&&!pickupTurn.fire,
          "resupply turns toward the observed location and levels pitch without firing");
    Input wrappedSupplyPitch=approachAmmoPickup({},0,290,.1f,ammo);
    check(wrappedSupplyPitch.pitchError==70&&wrappedSupplyPitch.mouseY==96,
          "native wrapped pitch 290 levels through positive seventy degrees");
    Input nearLevelSupply=approachAmmoPickup({},0,350,.1f,ammo);
    check(nearLevelSupply.pitchError==10&&nearLevelSupply.mouseY==96,
          "native wrapped pitch 350 levels through positive ten degrees");
    Input fullTurnSupply=approachAmmoPickup({},0,360,.1f,ammo);
    check(fullTurnSupply.pitchError==0&&fullTurnSupply.mouseY==0,
          "a full-turn level pitch cannot drive a spurious resupply camera turn");
    check(approachAmmoPickup({},180,0,.1f,ammo).backward,"a pickup behind the actor uses ordinary backward movement while turning");
    check(!approachAmmoPickup({},0,0,0,ammo).valid&&!approachAmmoPickup({},0,0,.1f,nullptr).valid,
          "invalid sensitivity or absent pickup releases resupply input");
    MovementRecovery supplyRecovery{};
    recoverStalledMovement(resupply,{},100,supplyRecovery,true);
    Input supplyEscape=recoverStalledMovement(resupply,{},450,supplyRecovery,true);
    check(supplyEscape.recovery&&supplyEscape.right&&!supplyEscape.forward&&supplyRecovery.targetTracked&&supplyRecovery.pickup==90,
          "blocked pickup navigation uses tracked-goal recovery despite having no enemy ID");
    Input differentSupply=resupply;differentSupply.pickup=91;
    recoverStalledMovement(differentSupply,{},460,supplyRecovery,true);
    check(supplyRecovery.pickup==91&&supplyRecovery.active&&supplyRecovery.lastProgressAt==100,
          "a replacement pickup does not grant a stationary player a new stall grace period");
    Input supplyProgress=recoverStalledMovement(differentSupply,{0,0,.5f},470,supplyRecovery,true);
    check(!supplyProgress.recovery&&!supplyRecovery.active&&supplyRecovery.lastProgressAt==470,
          "real approach toward a pickup clears its native movement recovery");
    Weapon emptySupplies[]={{0,0,6},{0,0,0},{48,144,20}};
    check(chooseWeapon(emptySupplies,3)==-1&&chooseResupplyWeapon(emptySupplies,3)==0,
          "resupply presents the empty primary firearm to retail pickup handling");
    Weapon invalidSupplies[]={{-1,0,6},{0,0,0},{48,144,20}};
    check(chooseResupplyWeapon(invalidSupplies,3)==1,"resupply rejects corrupt weapon ammunition before selecting a valid sidearm");
    check(chooseResupplyWeapon(emptySupplies+2,1)==-1&&chooseResupplyWeapon(nullptr,3)==-1,
          "missing firearms cannot create a resupply weapon selection");
    Target targets[]={{9,{20,0,0},80},{7,{4,0,0},100},{5,{0,0,2},0},{8,{std::numeric_limits<float>::quiet_NaN(),0,0},20}};
    const Target* selected=nearestTarget({0,0,0},targets,4);
    check(selected&&selected->id==7,"nearest living finite enemy selected");
    check(nearestTarget({0,0,0},nullptr,4)==nullptr,"missing target list is idle");
    check(nearestTarget({std::numeric_limits<float>::infinity(),0,0},targets,4)==nullptr,"invalid player position is idle");
    Target ties[]={{12,{1,0,0},1},{11,{-1,0,0},1}};
    check(nearestTarget({},ties,2)->id==11,"equal-distance target selection is deterministic");
    check(mouseDelta(1000,.01f)==96&&mouseDelta(-1000,.01f)==-96,"relative mouse steps are bounded");
    check(mouseDelta(10,0)==0&&mouseDelta(std::numeric_limits<float>::quiet_NaN(),1)==0,"invalid mouse scale cannot generate movement");
    Weapon firearm{12,48,1};Target ahead{7,{0,.2f,24},100};
    Input moving=aimAndMove({},0,0,.1f,&ahead,firearm,300,false);
    check(moving.valid&&moving.target==7&&moving.forward&&moving.distance>8,"living target requests collision-driven forward movement");
    check(moving.targetPosition.x==ahead.position.x&&moving.targetPosition.y==ahead.position.y&&
          moving.targetPosition.z==ahead.position.z,"natural input carries the selected target world position into recovery tracking");
    check(moving.horizontalDistance==24.0f&&moving.verticalDifference==0.0f,"input sample preserves horizontal range and vertical target offset");
    check(moving.fire&&moving.mouseX==0&&moving.mouseY==0,"aligned automatic weapon emits native fire sample");
    check(moving.yawError==0&&moving.pitchError==0,"aligned target reports zero angular error");
    Input closerRange=aimAndMove({},0,0,.1f,&ahead,firearm,300,false,18.f);
    check(closerRange.valid&&closerRange.forward&&!closerRange.fire&&moving.fire,
          "the same twenty-four-metre target is approached without spending ammunition under the eighteen-metre limit");
    Target reducedBoundary{7,{0,.2f,18},100};
    Input reducedFire=aimAndMove({},0,0,.1f,&reducedBoundary,firearm,300,false,18.f);
    check(reducedFire.fire&&reducedFire.forward,"a target at the reduced firing limit is fired on while the native approach continues");
    Target reducedSpacing{7,{0,.2f,15.9f},100};
    Input reducedStrafe=aimAndMove({},0,0,.1f,&reducedSpacing,firearm,300,false,18.f);
    check(reducedStrafe.fire&&reducedStrafe.right&&!reducedStrafe.forward&&!reducedStrafe.backward,
          "the reduced range settles into lateral spacing inside its firing window");
    Target reducedElevated{7,{0,15.2f,15},100};
    Input reducedHeight=aimAndMove({},0,-45,.1f,&reducedElevated,firearm,300,false,18.f);
    check(reducedHeight.forward&&!reducedHeight.right&&!reducedHeight.fire,
          "a vertical offset outside the reduced three-dimensional range cannot create a stationary strafe dead zone");
    check(validNaturalFirearmRange(14)&&validNaturalFirearmRange(36)&&!validNaturalFirearmRange(13.99f)&&
          !validNaturalFirearmRange(36.01f)&&!validNaturalFirearmRange(NAN),"firearm range validation admits only finite bounded distances");
    check(!aimAndMove({},0,0,.1f,&ahead,firearm,300,false,NAN).valid,
          "an invalid range releases every generated combat input");
    Input pulseOff=aimAndMove({},0,0,.1f,&ahead,firearm,1000,false);
    check(!pulseOff.fire,"automatic fire sample releases between bursts");
    Target side{7,{12,.2f,0},100};Input turn=aimAndMove({},0,0,.1f,&side,firearm,300,false);
    check(turn.valid&&turn.mouseX==96&&!turn.forward&&turn.right,"target to the right requests native right strafe while turning");
    check(turn.yawError>89&&turn.yawError<=91,"turning sample reports its measured yaw error");
    Target sideLeft{7,{-12,.2f,0},100};
    Input turnLeft=aimAndMove({},0,0,.1f,&sideLeft,firearm,300,false);
    check(turnLeft.left&&!turnLeft.right,"target to the left requests native left strafe while turning");
    Target farSide{7,{30,.2f,0},100};
    Input farTurn=aimAndMove({},0,0,.1f,&farSide,firearm,300,false);
    check(farTurn.forward&&farTurn.right&&!farTurn.backward&&!farTurn.left,
          "distant target keeps forward pressure while native input turns and strafes");
    Target midSide{7,{15,.2f,0},100};
    Input midTurn=aimAndMove({},0,0,.1f,&midSide,firearm,300,false);
    check(!midTurn.forward&&midTurn.right,
          "mid-range firearm turning keeps its existing lateral spacing");
    Target behind{7,{0,.2f,-22},100};
    Input turnBack=aimAndMove({},0,0,.1f,&behind,firearm,300,false);
    check(turnBack.backward&&!turnBack.forward,"target behind requests backward approach");
    Target elevated{7,{0,10.2f,24},100};
    Input elevatedApproach=aimAndMove({},0,0,.1f,&elevated,firearm,300,false);
    check(elevatedApproach.forward&&elevatedApproach.verticalDifference==10.0f,"large vertical offset does not suppress native horizontal approach");
    Target close{7,{0,.2f,1},100};Input retreat=aimAndMove({},0,0,.1f,&close,firearm,300,false);
    check(retreat.backward&&retreat.fire,"near firearm target requests normal retreat while firing");
    Target firearmBoundaryBack{7,{0,.2f,9.99f},100};
    Input firearmBack=aimAndMove({},0,0,.1f,&firearmBoundaryBack,firearm,300,false);
    check(firearmBack.backward&&!firearmBack.forward&&!firearmBack.left&&!firearmBack.right,"firearm below ten meters retreats without lateral drift");
    Target firearmBoundarySide{7,{0,.2f,10.0f},100};
    Input firearmSide=aimAndMove({},0,0,.1f,&firearmBoundarySide,firearm,300,false);
    check(!firearmSide.forward&&!firearmSide.backward&&firearmSide.right&&!firearmSide.left,"firearm at ten meters enters the native right strafe band");
    Target firearmMidRange{7,{0,.2f,19.99f},100};
    Input firearmMid=aimAndMove({},0,0,.1f,&firearmMidRange,firearm,300,false);
    check(!firearmMid.forward&&!firearmMid.backward&&firearmMid.right&&!firearmMid.left,"firearm below twenty meters keeps lateral pressure");
    Target firearmFarBoundary{7,{0,.2f,20.0f},100};
    Input firearmFar=aimAndMove({},0,0,.1f,&firearmFarBoundary,firearm,300,false);
    check(firearmFar.forward&&!firearmFar.backward&&!firearmFar.left&&!firearmFar.right,"firearm at twenty meters returns to the far approach band");
    Target firearmRight{7,{8,.2f,8},100};
    Input firearmRightInput=aimAndMove({},0,0,.1f,&firearmRight,firearm,300,false);
    check(firearmRightInput.right&&!firearmRightInput.left,"firearm mid-range target on the right strafes right");
    Target firearmLeft{7,{-8,.2f,8},100};
    Input firearmLeftInput=aimAndMove({},0,0,.1f,&firearmLeft,firearm,300,false);
    check(firearmLeftInput.left&&!firearmLeftInput.right,"firearm mid-range target on the left strafes left");
    Weapon grenade{200,200,19};
    Target grenadeMidRange{7,{0,.2f,12},100};
    Input grenadeInput=aimAndMove({},0,0,.1f,&grenadeMidRange,grenade,300,false);
    check(grenadeInput.forward&&!grenadeInput.backward&&!grenadeInput.left&&!grenadeInput.right,"non-firearm mid-range input keeps its existing forward strategy");
    Weapon knife{48,144,20};Target withinKnifeRange{7,{0,.2f,1.5f},100};
    Input knifeAttack=aimAndMove({},0,0,.1f,&withinKnifeRange,knife,300,false);
    check(knifeAttack.valid&&knifeAttack.fire,"tactical knife uses the native attack input within melee range");
    check(aimAndMove({},0,0,.1f,&withinKnifeRange,knife,300,false,18.f).fire,
          "a reduced firearm range preserves the native two-metre tactical knife attack");
    Target outsideKnifeRange{7,{0,.2f,4.0f},100};
    Input knifeApproach=aimAndMove({},0,0,.1f,&outsideKnifeRange,knife,300,false);
    check(!knifeApproach.fire&&knifeApproach.forward,"tactical knife approaches through native movement outside melee range");
    Target knifeClose{7,{0,.2f,.5f},100};
    check(aimAndMove({},0,0,.1f,&knifeClose,knife,300,false).backward,"tactical knife retains separation at point-blank contact");
    Target meleeBlockedTarget{7,{0,.2f,12},100};
    Input meleeApproach=aimAndMove({},0,0,.1f,&meleeBlockedTarget,knife,300,false);
    check(meleeApproach.forward&&!meleeApproach.fire,"melee approach keeps native forward pressure outside attack range");
    MovementRecovery meleeRecovery{};
    meleeApproach.target=7;meleeApproach.horizontalDistance=12.0f;
    recoverStalledMovement(meleeApproach,{},100,meleeRecovery,true);
    check(!recoverStalledMovement(meleeApproach,{},449,meleeRecovery,true).recovery,
          "melee approach receives its initial native progress grace period");
    Input meleeSidestep=recoverStalledMovement(meleeApproach,{},450,meleeRecovery,true);
    check(meleeSidestep.recovery&&!meleeSidestep.forward&&meleeSidestep.right&&!meleeSidestep.left,
          "melee recovery starts with a bounded pure native sidestep");
    Input meleeReapproach=recoverStalledMovement(meleeApproach,{},750,meleeRecovery,true);
    check(meleeReapproach.recovery&&meleeReapproach.forward&&meleeReapproach.right,
          "melee recovery resumes forward pressure after the corner-clearing pulse");
    Input meleeRelease=recoverStalledMovement(meleeApproach,{},1350,meleeRecovery,true);
    check(!meleeRelease.recovery&&meleeRelease.forward&&!meleeRelease.left&&!meleeRelease.right,
          "melee recovery releases injected keys after its bounded approach window");
    Input meleeSecond=recoverStalledMovement(meleeApproach,{},1700,meleeRecovery,true);
    check(meleeSecond.recovery&&!meleeSecond.forward&&meleeSecond.left&&!meleeSecond.right,
          "melee retries alternate native sides after an unsuccessful pass");
    recoverStalledMovement(meleeApproach,{},2600,meleeRecovery,true);
    Input meleeThird=recoverStalledMovement(meleeApproach,{},2950,meleeRecovery,true);
    check(meleeThird.recovery&&!meleeThird.forward&&meleeThird.right&&!meleeThird.left,
          "melee makes a third bounded side approach before escalating recovery");
    recoverStalledMovement(meleeApproach,{},3850,meleeRecovery,true);
    Input meleeBackoff=recoverStalledMovement(meleeApproach,{},4200,meleeRecovery,true);
    check(meleeBackoff.recovery&&meleeBackoff.backward&&!meleeBackoff.forward&&
          !meleeBackoff.left&&!meleeBackoff.right&&meleeRecovery.stalledAttempts==3,
          "repeated melee stalls begin with a bounded native backoff");
    Input meleeDetour=recoverStalledMovement(meleeApproach,{},4600,meleeRecovery,true);
    check(meleeDetour.recovery&&!meleeDetour.forward&&!meleeDetour.backward&&
          meleeDetour.right&&!meleeDetour.left,
          "repeated melee stalls hold a pure lateral route after backoff");
    Input meleeReapproachEscalated=recoverStalledMovement(meleeApproach,{},5200,meleeRecovery,true);
    check(meleeReapproachEscalated.recovery&&meleeReapproachEscalated.forward&&
          meleeReapproachEscalated.right&&!meleeReapproachEscalated.backward,
          "repeated melee stalls resume native forward pressure after the detour");
    check(recoverStalledMovement(meleeApproach,{},6399,meleeRecovery,true).recovery,
          "escalated melee reapproach holds its direction until the recovery deadline");
    Input meleeDetourReleased=recoverStalledMovement(meleeApproach,{},6400,meleeRecovery,true);
    check(!meleeDetourReleased.recovery&&!meleeRecovery.active&&
          meleeDetourReleased.forward&&!meleeDetourReleased.left&&!meleeDetourReleased.right&&
          meleeRecovery.stalledAttempts==4,
          "escalated melee recovery releases injected keys after a failed pass");
    Input closeFirearm{};closeFirearm.valid=true;closeFirearm.target=7;
    closeFirearm.targetPosition={0,.2f,8.5f};closeFirearm.horizontalDistance=8.5f;
    closeFirearm.backward=true;MovementRecovery closeFirearmRecovery{};
    recoverStalledMovement(closeFirearm,{},100,closeFirearmRecovery);
    for(unsigned pass=0;pass<3;++pass){
        std::uint32_t start=450u+pass*1550u;
        recoverStalledMovement(closeFirearm,{},start,closeFirearmRecovery);
        recoverStalledMovement(closeFirearm,{},start+1200u,closeFirearmRecovery);
    }
    Input firearmClear=recoverStalledMovement(closeFirearm,{},5100,closeFirearmRecovery);
    check(firearmClear.recovery&&!firearmClear.forward&&!firearmClear.backward&&
          firearmClear.left&&!firearmClear.right&&closeFirearmRecovery.stalledAttempts==3,
          "a repeatedly stalled close-range firearm begins with a bounded pure lateral escape");
    Input firearmReapproach=recoverStalledMovement(closeFirearm,{},5500,closeFirearmRecovery);
    check(firearmReapproach.recovery&&firearmReapproach.forward&&!firearmReapproach.backward&&
          firearmReapproach.left&&!firearmReapproach.right,
          "close-range firearm resumes a bounded native approach after clearing laterally");
    check(recoverStalledMovement(closeFirearm,{},7299,closeFirearmRecovery).recovery,
          "close-range firearm recovery remains active through its bounded approach window");
    Input firearmRecoveryReleased=recoverStalledMovement(closeFirearm,{},7300,closeFirearmRecovery);
    check(!firearmRecoveryReleased.recovery&&!closeFirearmRecovery.active&&
          firearmRecoveryReleased.backward&&closeFirearmRecovery.stalledAttempts==4,
          "close-range firearm recovery releases to its native keep-out input at the deadline");
    meleeApproach.horizontalDistance=1.9f;meleeApproach.fire=true;
    Input meleeInRange=recoverStalledMovement(meleeApproach,{0,0,10.1f},6500,meleeRecovery,true);
    check(!meleeInRange.recovery&&meleeInRange.fire&&!meleeRecovery.active,
          "melee target progress clears recovery while retaining the retail fire decision");
    Input single=aimAndMove({},0,0,.1f,&ahead,firearm,100,true);
    check(single.fire,"semi-automatic weapon receives a press edge");
    check(!aimAndMove({},0,0,.1f,&ahead,firearm,600,true).fire,"semi-automatic weapon releases after its press edge");
    Input empty=aimAndMove({},0,0,.1f,&ahead,{0,35,1},100,false);
    check(!empty.fire&&empty.reload,"empty weapon reloads through input without firing");
    Input idle=aimAndMove({},0,0,.1f,nullptr,firearm,100,false);
    check(!idle.valid&&!idle.fire&&!idle.reload&&!idle.forward,"no enemy produces no movement, fire or reload");
    Weapon inventory[]={{0,20,0},{3,0,6},{0,5,21}};
    check(chooseWeapon(inventory,3)==1,"loaded firearm preferred to reserve-only firearm and loaded sidearm");
    Weapon firearmAndMelee[]={{12,48,6},{80,120,20}};
    check(chooseWeapon(firearmAndMelee,2)==0,"firearm preferred to higher-ammo knife");
    Weapon firearmAndGrenade[]={{6,12,0},{200,200,19}};
    check(chooseWeapon(firearmAndGrenade,2)==0,"firearm preferred to higher-ammo grenade");
    Weapon meleeOnly[]={{80,120,20}};
    check(chooseWeapon(meleeOnly,1)==-1,"knife-only inventory does not select a melee weapon");
    Weapon emptyFirearmAndMelee[]={{0,0,6},{100,200,20}};
    check(chooseWeapon(emptyFirearmAndMelee,2)==-1,"empty firearm does not fall back to knife");
    Weapon reserveFirearmAndMelee[]={{0,22,24},{500,500,20}};
    check(chooseWeapon(reserveFirearmAndMelee,2)==0,"reserve firearm preferred to loaded knife");
    Weapon reserves[]={{0,20,0},{0,10,6}};
    check(chooseWeapon(reserves,2)==0,"largest reserve selected among firearms");
    Weapon firearmAmmo[]={{2,5,6},{8,1,24}};
    check(chooseWeapon(firearmAmmo,2)==1,"loaded-ammo scoring compares eligible firearms");
    Weapon exhausted[]={{0,0,6},{-1,5,0},{0,4,19}};
    check(chooseWeapon(exhausted,3)==-1,"exhausted, invalid or non-firearm weapons are ignored");
    Weapon allSpentWithKnife[]={{0,0,6},{0,0,0},{48,144,20}};
    check(chooseCombatWeapon(allSpentWithKnife,3)==2,"tactical knife is selected only after every firearm is exhausted");
    Weapon loadedGunAndKnife[]={{1,0,6},{0,0,0},{48,144,20}};
    check(chooseCombatWeapon(loadedGunAndKnife,3)==0,"loaded firearm remains preferred over the tactical knife");
    Weapon reserveGunAndKnife[]={{0,8,6},{0,0,0},{48,144,20}};
    check(chooseCombatWeapon(reserveGunAndKnife,3)==0,"reserve firearm remains preferred over the tactical knife");
    Weapon activeFirst[]={{7,120,6},{12,48,0},{48,144,20}};
    check(chooseCombatWeapon(activeFirst,3,0)==0,"active firearm stays selected while another firearm has more rounds");
    activeFirst[0]={0,0,6};
    check(chooseCombatWeapon(activeFirst,3,0)==1,"spent active firearm selects the next available firearm");
    Weapon sidearmActive[]={{0,120,6},{4,16,0},{48,144,20}};
    check(chooseCombatWeapon(sidearmActive,3,1)==0,"active sidearm returns to a usable primary magazine");
    sidearmActive[0]={0,30,6};
    check(chooseCombatWeapon(sidearmActive,3,1)==0,"active sidearm returns to a primary with reserve ammunition");
    sidearmActive[0]={0,0,6};
    check(chooseCombatWeapon(sidearmActive,3,1)==1,"spent primary preserves a usable active sidearm");
    sidearmActive[1]={0,0,0};
    check(chooseCombatWeapon(sidearmActive,3,1)==2,"empty primary and sidearm fall back to a usable knife");
    check(chooseCombatWeapon(sidearmActive,3,-1)==2,"missing active slot selects the best valid combat slot");
    sidearmActive[2]={0,0,20};
    check(chooseCombatWeapon(sidearmActive,3,3)==2,"out-of-range active slot safely falls back to the available knife");
    Weapon knifeActive[]={{0,0,6},{0,0,0},{48,144,20}};
    check(chooseCombatWeapon(knifeActive,3,2)==2,"active knife remains selected once all firearms are exhausted");
    Weapon fourSlots[]={{0,0,6},{0,0,0},{5,90,24},{48,144,20}};
    check(chooseCombatWeapon(fourSlots,4)==2,"third-slot firearm is selected before the knife when earlier slots are empty");
    check(chooseCombatWeapon(fourSlots,4,2)==2,"active third-slot firearm remains selected while it can still reload");
    fourSlots[2]={0,0,24};
    check(chooseCombatWeapon(fourSlots,4,2)==3,"fourth-slot knife is selected only after the third-slot firearm is exhausted");
    fourSlots[3]={1,0,35};
    check(chooseCombatWeapon(fourSlots,4,2)==3,"fourth-slot firearm remains eligible after respawn or inventory changes");
    check(naturalPlayerCanAct(1)&&naturalPlayerCanAct(60)&&!naturalPlayerCanAct(0)&&!naturalPlayerCanAct(-1),"only living players receive natural combat input");
    bool observedDeath=false;
    check(!observeNaturalRespawn(50,observedDeath)&&!observedDeath,"a living player does not create a respawn edge");
    check(!observeNaturalRespawn(0,observedDeath)&&observedDeath,"a zero-health sample records a death edge");
    check(observeNaturalRespawn(50,observedDeath)&&!observedDeath,"the first living sample after death is a respawn edge");
    check(!observeNaturalRespawn(50,observedDeath),"continued living samples do not repeat the respawn edge");
    Weapon respawnInventory[]={{30,120,6},{6,48,0},{48,144,20}};
    check(chooseRespawnWeapon(respawnInventory,3,2)==0,"respawn reevaluation prefers the best available firearm over the old knife slot");
    Weapon respawnReserve[]={{0,120,6},{0,0,0},{48,144,20}};
    check(chooseRespawnWeapon(respawnReserve,3,2)==0,"respawn reevaluation accepts a reserve-only firearm");
    Target pulseTarget{7,{0,.2f,6},100};
    Input closeRange=aimAndMove({},0,0,.1f,&pulseTarget,grenade,300,false);
    check(closeRange.valid&&!closeRange.forward&&!closeRange.backward&&!closeRange.left&&!closeRange.right,"non-firearm close-range sample retains its neutral movement policy");
    Input pulseA=closeRangeMovementPulse(closeRange,0,false);
    check(pulseA.left&&!pulseA.right&&pulseA.fire,"first close-range pulse adds only a short native left strafe and preserves fire");
    Input pulseAEnd=closeRangeMovementPulse(closeRange,319,false);
    check(pulseAEnd.left&&!pulseAEnd.right,"close-range left pulse remains bounded through its active edge");
    Input pulseGap=closeRangeMovementPulse(closeRange,320,false);
    check(!pulseGap.left&&!pulseGap.right,"close-range pulse releases all lateral keys outside its active window");
    Input pulseB=closeRangeMovementPulse(closeRange,500,false);
    check(!pulseB.left&&pulseB.right,"close-range pulse alternates to the opposite native side");
    check(!closeRangeMovementPulse(closeRange,0,true).left&&!closeRangeMovementPulse(closeRange,0,true).right,"melee input does not receive firearm sidestep pulses");
    Weapon noKnife[]={{0,0,6},{0,0,0},{48,144,71}};
    check(chooseCombatWeapon(noKnife,3)==-1,"unknown melee templates do not trigger unverified fallback attacks");
    Weapon readySidearm[]={{0,0,6},{4,16,0},{48,144,20}};
    Input gated=aimAndMove({},0,0,.1f,&ahead,firearm,300,false);
    gateCombatInput(gated,sidearmActive,3,0,1);
    check(!gated.fire&&!gated.reload,"slot mismatch pauses fire and reload until native selection settles");
    gated=aimAndMove({},0,0,.1f,&ahead,firearm,300,false);
    gateCombatInput(gated,readySidearm,3,1,1);
    check(gated.fire,"matching active sidearm allows fire input");
    gated.reload=true;sidearmActive[1]={0,16,0};
    gateCombatInput(gated,readySidearm,3,0,1);
    check(!gated.reload,"active weapon data with a non-matching request cannot reload");
    gated=aimAndMove({},0,0,.1f,&ahead,firearm,300,false);
    gateCombatInput(gated,sidearmActive,3,1,4);
    check(!gated.fire&&!gated.reload,"out-of-range active slot pauses combat input");
    check(firearmIndex(6)&&firearmIndex(0)&&firearmIndex(15)&&firearmIndex(31)&&firearmIndex(47)&&
          !firearmIndex(20)&&!firearmIndex(19)&&!firearmIndex(139)&&!firearmIndex(140),
          "catalogue firearm slots and internal shotgun templates exclude melee and grenade ranges");
    Input requested{};requested.valid=true;requested.forward=true;MovementRecovery walking{};
    recoverStalledMovement(requested,{},100,walking);
    recoverStalledMovement(requested,{.1f,0,0},500,walking);
    recoverStalledMovement(requested,{.2f,0,0},900,walking);
    recoverStalledMovement(requested,{.3f,0,0},1300,walking);
    recoverStalledMovement(requested,{.4f,0,0},1700,walking);
    check(walking.lastProgressAt==1700&&!walking.active,"small native steps accumulate against a stable progress anchor");
    recoverStalledMovement(requested,{.5f,0,0},2100,walking);
    check(walking.lastProgressAt==1700&&!walking.active,"subthreshold per-frame movement does not trigger false recovery");
    MovementRecovery recovery{};
    check(!recoverStalledMovement(requested,{},100,recovery).recovery,"stall timer starts from the first native position sample");
    check(!recoverStalledMovement(requested,{},2299,recovery).recovery,"ordinary movement gets a full progress grace period");
    Input sidestep=recoverStalledMovement(requested,{},2300,recovery);
    check(sidestep.recovery&&sidestep.right&&sidestep.forward,"stalled native forward movement adds a right sidestep without teleporting");
    check(recoverStalledMovement(requested,{},2600,recovery).recovery,"sidestep remains stable for its bounded pulse");
    Input released=recoverStalledMovement(requested,{},2950,recovery);
    check(!released.recovery&&!released.right,"sidestep pulse releases before the next recovery attempt");
    Input opposite=recoverStalledMovement(requested,{},5150,recovery);
    check(opposite.recovery&&opposite.left&&!opposite.right,"second stalled attempt alternates to the other side");
    MovementRecovery hostRecovery{};Input hostApproach=requested;
    hostApproach.target=42;hostApproach.targetPosition={0,0,12};hostApproach.horizontalDistance=12;
    recoverStalledMovement(hostApproach,{},100,hostRecovery,false,false);
    Input hostFirstSidestep=recoverStalledMovement(hostApproach,{},450,hostRecovery,false,false);
    check(hostFirstSidestep.recovery&&hostFirstSidestep.left&&!hostFirstSidestep.right,
          "host movement recovery can begin with the opposite native sidestep");
    Input progressed=recoverStalledMovement(requested,{.5f,0,0},5200,recovery);
    check(!progressed.recovery&&!recovery.active,"real native displacement clears the recovery state");
    check(!recoverStalledMovement(requested,{.5f,0,0},7399,recovery).recovery,"movement progress restarts the grace period");
    check(recoverStalledMovement(requested,{.5f,0,0},7400,recovery).recovery,"a later stall can trigger recovery again");
    MovementRecovery targetRecovery{};Input approach=requested;approach.target=42;approach.horizontalDistance=22.4f;
    approach.targetPosition={1.0f,0,22.4f};
    recoverStalledMovement(approach,{1.0f,0,0},100,targetRecovery);
    approach.horizontalDistance=22.3f;
    recoverStalledMovement(approach,{1.6f,0,0},449,targetRecovery);
    check(targetRecovery.lastProgressAt==100,"a real lateral displacement that does not close target range is not approach progress");
    check(!recoverStalledMovement(approach,{1.6f,0,0},449,targetRecovery).recovery,"tracked target keeps the initial grace period");
    Input targetSidestep=recoverStalledMovement(approach,{1.6f,0,0},450,targetRecovery);
    check(targetSidestep.recovery&&targetSidestep.forward&&targetSidestep.right,"far tracked target starts a native forward sidestep without dropping forward");
    check(recoverStalledMovement(approach,{1.0f,0,0},1649,targetRecovery).recovery,"first tracked-target sidestep remains active for its bounded pulse");
    Input targetRelease1=recoverStalledMovement(approach,{1.0f,0,0},1650,targetRecovery);
    check(!targetRelease1.recovery&&targetRecovery.nextRight&&targetRecovery.stalledAttempts==1,"first failed sidestep keeps its native direction for another pass");
    check(!recoverStalledMovement(approach,{1.0f,0,0},1999,targetRecovery).recovery,"tracked-target retry waits only the short cooldown");
    Input targetSidestep2=recoverStalledMovement(approach,{1.0f,0,0},2000,targetRecovery);
    check(targetSidestep2.recovery&&targetSidestep2.forward&&targetSidestep2.right,"second pass densely retries the same side while preserving forward");
    recoverStalledMovement(approach,{1.0f,0,0},3200,targetRecovery);
    Input targetSidestep3=recoverStalledMovement(approach,{1.0f,0,0},3550,targetRecovery);
    check(targetSidestep3.recovery&&targetSidestep3.forward&&targetSidestep3.right,"third pass continues the same side after the short retry delay");
    recoverStalledMovement(approach,{1.0f,0,0},4750,targetRecovery);
    check(!targetRecovery.nextRight&&targetRecovery.stalledAttempts==3,"three failed passes alternate to the opposite side");
    check(!recoverStalledMovement(approach,{1.0f,0,0},5099,targetRecovery).recovery,"opposite-side retry honors the same short cooldown");
    Input targetSidestep4=recoverStalledMovement(approach,{1.0f,0,0},5100,targetRecovery);
    check(targetSidestep4.recovery&&!targetSidestep4.forward&&targetSidestep4.backward&&!targetSidestep4.left&&!targetSidestep4.right,"three unsuccessful passes start a bounded native backoff without diagonal wall pressure");
    Input backoffEnd=recoverStalledMovement(approach,{1.0f,0,0},5499,targetRecovery);
    check(backoffEnd.recovery&&backoffEnd.backward&&!backoffEnd.forward&&!backoffEnd.left&&!backoffEnd.right,"backoff remains stable until its exact boundary");
    Input lateralStart=recoverStalledMovement(approach,{1.0f,0,0},5500,targetRecovery);
    check(lateralStart.recovery&&!lateralStart.forward&&!lateralStart.backward&&lateralStart.left&&!lateralStart.right,"backoff releases into pure native lateral movement on the opposite side");
    Input lateralEnd=recoverStalledMovement(approach,{1.0f,0,0},6499,targetRecovery);
    check(lateralEnd.recovery&&lateralEnd.left&&!lateralEnd.forward&&!lateralEnd.backward,"pure lateral movement does not press forward before its deadline");
    Input reapproach=recoverStalledMovement(approach,{1.0f,0,0},6500,targetRecovery);
    check(reapproach.recovery&&reapproach.forward&&!reapproach.backward&&reapproach.left,"lateral phase resumes the original forward approach at its exact boundary");
    check(recoverStalledMovement(approach,{1.0f,0,0},7699,targetRecovery).recovery,"escalated recovery keeps a bounded reapproach pulse");
    Input detourReleased=recoverStalledMovement(approach,{1.0f,0,0},7700,targetRecovery);
    check(!detourReleased.recovery&&!detourReleased.left&&detourReleased.forward&&targetRecovery.stalledAttempts==4,"escalated recovery releases all injected direction keys at its deadline");
    Input detourRetry=recoverStalledMovement(approach,{1.0f,0,0},8050,targetRecovery);
    check(detourRetry.backward&&!detourRetry.left&&targetRecovery.nextRight==false,"a repeated detour keeps the selected side while backing off");
    Input backwardApproach=approach;backwardApproach.forward=false;backwardApproach.backward=true;
    Input backwardRecovery=recoverStalledMovement(backwardApproach,{1.0f,0,0},8060,targetRecovery);
    check(backwardRecovery.recovery&&backwardRecovery.backward&&!backwardRecovery.forward&&backwardRecovery.left,"turning or backward approach is not forced into a forward-only escape phase");
    Input lateralApproach=approach;lateralApproach.forward=false;lateralApproach.right=true;
    Input lateralRecovery=recoverStalledMovement(lateralApproach,{1.0f,0,0},8070,targetRecovery);
    check(lateralRecovery.recovery&&!lateralRecovery.forward&&!lateralRecovery.backward&&lateralRecovery.left&&!lateralRecovery.right,"lateral approach keeps a native sidestep without inventing longitudinal intent");
    Input aimedApproach=approach;aimedApproach.fire=true;aimedApproach.reload=true;aimedApproach.mouseX=17;aimedApproach.mouseY=-9;
    Input aimedRecovery=recoverStalledMovement(aimedApproach,{1.0f,0,0},8080,targetRecovery);
    check(aimedRecovery.fire&&aimedRecovery.reload&&aimedRecovery.mouseX==17&&aimedRecovery.mouseY==-9&&aimedRecovery.target==approach.target&&aimedRecovery.horizontalDistance==approach.horizontalDistance,"movement recovery preserves native aim, trigger, reload and target observations");
    MovementRecovery changedTargetRecovery=targetRecovery;Input changedTarget=approach;changedTarget.target=43;
    Input changedTargetInput=recoverStalledMovement(changedTarget,{1.0f,0,0},8090,changedTargetRecovery);
    check(changedTargetInput.recovery&&changedTargetInput.backward&&!changedTargetInput.forward&&changedTargetRecovery.active&&
          changedTargetRecovery.stalledAttempts==4&&changedTargetRecovery.lastProgressAt==7700&&changedTargetRecovery.target==43,
          "a target identity change updates metadata without resetting the active stall recovery");
    MovementRecovery earlyProgressRecovery=targetRecovery;Input earlyProgress=approach;
    earlyProgress.horizontalDistance=21.0f;earlyProgress.targetPosition={1.0f,0,21.0f};
    Input earlyProgressInput=recoverStalledMovement(earlyProgress,{1.0f,0,0},8090,earlyProgressRecovery);
    check(earlyProgressInput.recovery&&earlyProgressRecovery.active&&earlyProgressRecovery.stalledAttempts==4&&
          earlyProgressRecovery.lastProgressAt==7700,
          "an approaching NPC cannot cancel backoff while the player remains still");
    MovementRecovery invalidRecovery=targetRecovery;Input invalidApproach=approach;invalidApproach.valid=false;
    recoverStalledMovement(invalidApproach,{1.0f,0,0},8090,invalidRecovery);
    check(!invalidRecovery.initialized&&!invalidRecovery.active&&invalidRecovery.stalledAttempts==0,"an invalid natural decision cancels all escalated movement state");
    approach.horizontalDistance=21.99f;
    Input targetProgress=recoverStalledMovement(approach,{1.0f,0,.41f},12600,targetRecovery);
    check(!targetProgress.recovery&&!targetRecovery.active&&targetRecovery.lastProgressAt==12600&&targetRecovery.stalledAttempts==0,
          "at least 0.4 metres of actual approach clears sidestep recovery");
    MovementRecovery approachingNpcRecovery{};Input approachingNpc=requested;
    approachingNpc.target=51;approachingNpc.horizontalDistance=20.0f;approachingNpc.targetPosition={2.0f,0,20.0f};
    recoverStalledMovement(approachingNpc,{2.0f,0,0},20000,approachingNpcRecovery);
    approachingNpc.horizontalDistance=18.0f;approachingNpc.targetPosition={2.0f,0,18.0f};
    check(!recoverStalledMovement(approachingNpc,{2.0f,0,0},20200,approachingNpcRecovery).recovery&&
          approachingNpcRecovery.lastProgressAt==20000,
          "NPC movement toward a stationary player is not credited as player progress");
    approachingNpc.target=52;
    check(!recoverStalledMovement(approachingNpc,{2.0f,0,0},20249,approachingNpcRecovery).recovery&&
          approachingNpcRecovery.lastProgressAt==20000&&approachingNpcRecovery.target==52,
          "NPC approach and target switching do not create a new player-progress grace period");
    Input approachingNpcRecoveryStart=recoverStalledMovement(approachingNpc,{2.0f,0,0},20350,approachingNpcRecovery);
    check(approachingNpcRecoveryStart.recovery&&approachingNpcRecovery.active&&
          approachingNpcRecovery.lastProgressAt==20000&&approachingNpcRecovery.target==52,
          "a stationary player enters recovery on schedule while the NPC closes in");
    Input noMove{};noMove.valid=true;
    check(!recoverStalledMovement(noMove,{.5f,0,0},7410,recovery).recovery&&!recovery.active,"no movement intent clears pending stall recovery");
    noMove.target=approach.target;noMove.horizontalDistance=approach.horizontalDistance;
    noMove.targetPosition=approach.targetPosition;
    recoverStalledMovement(approach,{1.2f,0,0},12950,targetRecovery);
    recoverStalledMovement(approach,{1.2f,0,0},14150,targetRecovery);
    Input stopped=recoverStalledMovement(noMove,{1.2f,0,0},14200,targetRecovery);
    check(!stopped.recovery&&!targetRecovery.active&&targetRecovery.stalledAttempts==0,"stopping movement clears the failed-attempt escalation before a later approach");
    MovementRecovery wrapRecovery{};Input wrapApproach=requested;wrapApproach.target=17;wrapApproach.horizontalDistance=30;
    const std::uint32_t wrapStart=0xffffeb80u;
    recoverStalledMovement(wrapApproach,{},wrapStart,wrapRecovery);
    for(unsigned pass=0;pass<3;++pass){
        std::uint32_t start=wrapStart+350u+pass*1550u;
        recoverStalledMovement(wrapApproach,{},start,wrapRecovery);
        recoverStalledMovement(wrapApproach,{},start+1200u,wrapRecovery);
    }
    const std::uint32_t detourStart=wrapStart+5000u;
    Input wrappedBackoff=recoverStalledMovement(wrapApproach,{},detourStart,wrapRecovery);
    check(wrappedBackoff.recovery&&wrappedBackoff.backward,"escalated native backoff starts before a tick-counter wrap");
    Input wrappedLateral=recoverStalledMovement(wrapApproach,{},detourStart+400u,wrapRecovery);
    check(wrappedLateral.recovery&&wrappedLateral.left&&!wrappedLateral.forward&&!wrappedLateral.backward,"lateral phase timing remains bounded across a tick-counter wrap");
    Input wrappedForward=recoverStalledMovement(wrapApproach,{},detourStart+1400u,wrapRecovery);
    check(wrappedForward.recovery&&wrappedForward.forward&&wrappedForward.left,"reapproach timing remains bounded after tick-counter wrap");
    check(!recoverStalledMovement(wrapApproach,{},detourStart+2600u,wrapRecovery).recovery,"escalated native recovery expires correctly after tick-counter wrap");
    check(!recoverStalledMovement(requested,{std::numeric_limits<float>::infinity(),0,0},8000,recovery).recovery&&!recovery.initialized,"invalid position resets recovery instead of inventing movement");
    Input evadingRetreat{};evadingRetreat.valid=true;evadingRetreat.target=11;evadingRetreat.targetPosition={0,0,8};
    evadingRetreat.horizontalDistance=8;evadingRetreat.backward=true;evadingRetreat.fire=true;
    MovementRecovery retreatState{};recoverStalledMovement(evadingRetreat,{},100,retreatState);
    auto retreatProgress=recoverStalledMovement(evadingRetreat,{0,0,-.5f},500,retreatState);
    check(!retreatProgress.recovery&&retreatProgress.backward&&retreatProgress.fire&&retreatState.lastProgressAt==500,
          "successful firearm retreat counts actual displacement while increasing target range");
    Input strafe=evadingRetreat;strafe.backward=false;strafe.right=true;strafe.horizontalDistance=12;strafe.targetPosition={0,0,12};
    MovementRecovery strafeState{};recoverStalledMovement(strafe,{},100,strafeState);
    check(!recoverStalledMovement(strafe,{.5f,0,0},500,strafeState).recovery&&strafeState.lastProgressAt==500,
          "successful mid-range firearm strafing does not require closing enemy distance");
    MovementRecovery blockedRetreat{};recoverStalledMovement(evadingRetreat,{},100,blockedRetreat);
    check(recoverStalledMovement(evadingRetreat,{},450,blockedRetreat).recovery,
          "a firearm whose requested retreat remains stationary still enters recovery");
    MovementRecovery movingEnemy{};recoverStalledMovement(evadingRetreat,{},100,movingEnemy);
    Input closingEnemy=evadingRetreat;closingEnemy.targetPosition={0,0,6};closingEnemy.horizontalDistance=6;
    check(recoverStalledMovement(closingEnemy,{},450,movingEnemy).recovery&&movingEnemy.lastProgressAt==100,
          "enemy approach cannot be credited as successful player evasion");
    MovementRecovery blockedApproach{};Input occludedRetreat=evadingRetreat;occludedRetreat.staticOccluded=true;
    recoverStalledMovement(occludedRetreat,{},100,blockedApproach);
    check(recoverStalledMovement(occludedRetreat,{0,0,-.5f},450,blockedApproach).recovery,
          "moving away from an occluded approach goal retains target-progress recovery");
    Weapon lowPrimary[]={{9,0,6},{12,48,0},{48,144,20}};
    check(needsAmmoResupply(lowPrimary,3),"a nearly empty primary seeks native supply while a usable sidearm remains");
    lowPrimary[0].ammo=10;
    check(!needsAmmoResupply(lowPrimary,3),"ten primary rounds retain the normal combat decision boundary");
    lowPrimary[0]={0,30,6};
    check(!needsAmmoResupply(lowPrimary,3),"an empty primary with usable reserve reloads instead of requesting supply");
    lowPrimary[0]={0,0,6};
    check(needsAmmoResupply(lowPrimary,3)&&chooseResupplyWeapon(lowPrimary,3)==0,
          "a dry primary presents its firearm to retail pickup handling without exhausting the sidearm first");
    lowPrimary[0]={-1,0,6};
    check(!needsAmmoResupply(lowPrimary,3),"invalid primary ammunition is not interpreted as a valid low-ammo request");
    lowPrimary[0]={0,0,6};lowPrimary[1]={0,0,0};
    check(needsAmmoResupply(lowPrimary,3),"fully exhausted firearms preserve the existing resupply fallback");
    Pickup healthSupplies[]={{1,{0,0,1},8,true,0},{99,{0,0,4},0,true,0},
                             {2,{0,0,7},0,true,0},{3,{0,0,2},1,true,0}};
    check(nearestHealthPickup({},healthSupplies,4)==healthSupplies+1,
          "a health goal selects the closest real kind-zero pickup instead of ammo or an effect");
    check(nearestAmmoPickup({},healthSupplies,4)==healthSupplies,
          "adding health goals preserves the original ammunition-only selector");
    check(!nearestHealthPickup({},nullptr,4)&&!nearestHealthPickup({},healthSupplies,0),
          "missing health collections cannot invent a pickup");
    Pickup unavailableHealth{8,{0,0,1},0,false,0},coolingHealth{9,{0,0,1},0,true,.001f};
    check(!nearestHealthPickup({},&unavailableHealth,1)&&!nearestHealthPickup({},&coolingHealth,1),
          "inactive and cooling native health objects remain ineligible");
    Pickup highHealth{10,{0,3,1},0,true,0},invalidHealth{11,{0,0,1},0,true,NAN};
    check(!nearestHealthPickup({},&highHealth,1)&&!nearestHealthPickup({},&invalidHealth,1),
          "health goals preserve the native height boundary and reject invalid cooldowns");
    Pickup overlappingHealth[]={{90,{50.610f,8.970f,-2.670f},0,true,0},
                                 {12,{50.605f,8.970f,-2.675f},0,true,0}};
    Point woundedOrigin={44.348f,8.960f,-8.916f};
    check(nearestHealthPickup(woundedOrigin,overlappingHealth,2)==overlappingHealth+1,
          "the basic health selector retains its strict closest-coordinate comparison");
    check(nearestNativeHealthPickup(woundedOrigin,overlappingHealth,2)==overlappingHealth,
          "overlapping health objects retain the first eligible original native pointer");
    overlappingHealth[0].available=false;
    check(nearestNativeHealthPickup(woundedOrigin,overlappingHealth,2)==overlappingHealth+1,
          "an unavailable first native health object cannot mask a usable overlapping object");
    check(nativeHealthMaximum(50,1.f)==50&&nativeHealthMaximum(65,1.12f)==72,
          "the read-only Mode 6 health maximum follows the native base and multiplier truncation");
    check(!nativeHealthMaximum(0,1.f)&&!nativeHealthMaximum(50,0.f)&&!nativeHealthMaximum(50,-1.f),
          "invalid base health and nonpositive native multipliers do not trigger medical input");
    check(!nativeHealthMaximum(50,NAN)&&!nativeHealthMaximum(50,INFINITY)&&!nativeHealthMaximum(100000,2.f),
          "nonfinite or excessive native health maxima are rejected before integer conversion");
    check(needsHealthResupply(30,50)&&!needsHealthResupply(31,50),
          "a new medical search starts at the observed sixty-percent health boundary");
    check(needsHealthResupply(42,50,true)&&!needsHealthResupply(43,50,true),
          "an active medical search survives a small native heal and releases above eighty-five percent");
    check(!needsHealthResupply(0,50,true)&&!needsHealthResupply(-1,50,true)&&!needsHealthResupply(30,0),
          "dead actors and unknown native health maxima never request healing input");
    check(!needsHealthResupply(50,50,true)&&!needsHealthResupply(60,50,true),
          "full and naturally overfull health release an existing medical search");
    Input healthApproach=approachHealthPickup({},0,0,.1f,healthSupplies+1);
    check(healthApproach.valid&&healthApproach.resupply&&healthApproach.healing&&healthApproach.forward&&
          healthApproach.pickup==99&&healthApproach.target==0xffffffffu&&!healthApproach.fire&&!healthApproach.reload,
          "medical navigation delivers ordinary movement while leaving health and combat events native");
    check(!approachAmmoPickup({},0,0,.1f,healthSupplies+1).valid&&
          !approachHealthPickup({},0,0,.1f,healthSupplies).valid,
          "medical and ammunition approach APIs cannot exchange their native pickup kinds");
    Input healthArrived=approachHealthPickup({0,0,3.8f},0,0,.1f,healthSupplies+1);
    check(healthArrived.valid&&!healthArrived.forward&&!healthArrived.backward&&!healthArrived.left&&!healthArrived.right,
          "arrival at a health object releases movement for the native collision application");
    MovementRecovery healthRecovery{};
    recoverStalledMovement(healthApproach,{},100,healthRecovery,true);
    Input healthEscape=recoverStalledMovement(healthApproach,{},450,healthRecovery,true);
    check(healthEscape.recovery&&healthEscape.healing&&healthRecovery.pickup==99&&!healthEscape.fire,
          "blocked medical navigation reuses actual-player progress without generating a heal or attack");
    NavigationGraph medicalRamp;medicalRamp.spacing=.75f;
    medicalRamp.nodes={{{0,0,0},0,1},{{0,1,2},1,2},{{0,2,4},3,2},
                       {{0,3,6},5,2},{{0,4,8},7,1},{{2,8,0},8,0}};
    medicalRamp.edges={1,0,2,1,3,2,4,3};
    Pickup upperHealth[]={{101,{2,8,0},0,true,0},{102,{0,4,8},0,true,0},
                           {103,{.005f,4,7.995f},0,true,0}};
    check(!nearestNativeHealthPickup({},upperHealth,3),
          "the same-build control still rejects health on another floor");
    check(nearestRoutedHealthPickup(medicalRamp,{},upperHealth,3)==upperHealth+1,
          "cross-floor medical selection rejects the nearer disconnected floor and preserves native coincident order");
    upperHealth[1].available=false;
    check(nearestRoutedHealthPickup(medicalRamp,{},upperHealth,3)==upperHealth+2,
          "an unavailable first medical object releases its real coincident successor");
    upperHealth[1].available=true;
    check(!nearestRoutedHealthPickup({}, {},upperHealth,3)&&
          !nearestRoutedHealthPickup(medicalRamp,{NAN,0,0},upperHealth,3)&&
          !nearestRoutedHealthPickup(medicalRamp,{},nullptr,3),
          "missing graphs and invalid origins cannot authorize cross-floor medical selection");
    NavigationState upperMedicalState;
    Input uphillMedical=approachRoutedHealthPickup(medicalRamp,{},0,0,.1f,upperHealth+1,100,upperMedicalState);
    check(uphillMedical.valid&&uphillMedical.healing&&uphillMedical.resupply&&uphillMedical.navigating&&
          uphillMedical.pickup==102&&uphillMedical.forward&&uphillMedical.waypoint.z==2&&
          !uphillMedical.fire&&!uphillMedical.reload,
          "cross-floor medical input starts along the connected ramp and retains the exact pickup identity");
    NavigationState disconnectedMedical;
    check(!approachRoutedHealthPickup(medicalRamp,{},0,0,.1f,upperHealth,100,disconnectedMedical).valid&&
          !approachHealthPickup({},0,0,.1f,upperHealth+1).valid,
          "a disconnected target and an unproved direct cross-floor approach release all movement");
    check(!approachRoutedHealthPickup(medicalRamp,{},0,0,NAN,upperHealth+1,110,upperMedicalState).valid,
          "a proven medical route cannot bypass invalid native camera input");
    Pickup localMedical{104,{0,0,1},0,true,0};NavigationState localMedicalState;
    Input localMedicalInput=approachRoutedHealthPickup(medicalRamp,{},0,0,.1f,&localMedical,100,localMedicalState);
    check(localMedicalInput.valid&&!localMedicalInput.navigating&&localMedicalInput.pickup==104,
          "same-floor medical approach retains its existing input behavior");
    upperHealth[1].cooldown=1;upperHealth[2].kind=2;
    check(!nearestRoutedHealthPickup(medicalRamp,{},upperHealth,3),
          "route connectivity cannot make cooling health or ammunition a medical goal");
    Pickup upperAmmo[]={{201,{2,8,0},2,true,0},{202,{0,4,8},8,true,0},
                        {203,{.005f,4,7.995f},17,true,0}};
    check(!nearestNativeAmmoPickup({},upperAmmo,3)&&
          nearestRoutedAmmoPickup(medicalRamp,{},upperAmmo,3)==upperAmmo+1,
          "routed ammunition selects the nearest graph-connected floor while retaining native collision order");
    upperAmmo[1].available=false;
    check(nearestRoutedAmmoPickup(medicalRamp,{},upperAmmo,3)==upperAmmo+2,
          "an unavailable first coincident ammunition object releases its usable native successor");
    upperAmmo[1].available=true;
    check(!nearestRoutedAmmoPickup({}, {},upperAmmo,3)&&
          !nearestRoutedAmmoPickup(medicalRamp,{NAN,0,0},upperAmmo,3)&&
          !nearestRoutedAmmoPickup(medicalRamp,{},nullptr,3),
          "missing graphs and invalid origins cannot authorize cross-floor ammunition selection");
    NavigationState upperAmmoState;
    Input uphillAmmo=approachRoutedAmmoPickup(medicalRamp,{},0,0,.1f,upperAmmo+1,100,upperAmmoState);
    check(uphillAmmo.valid&&uphillAmmo.resupply&&!uphillAmmo.healing&&uphillAmmo.navigating&&
          uphillAmmo.pickup==202&&uphillAmmo.forward&&uphillAmmo.waypoint.z==2&&
          !uphillAmmo.fire&&!uphillAmmo.reload,
          "cross-floor ammunition input follows the connected ramp with exact pickup identity and native application");
    NavigationState disconnectedAmmo;
    check(!approachRoutedAmmoPickup(medicalRamp,{},0,0,.1f,upperAmmo,100,disconnectedAmmo).valid&&
          !approachAmmoPickup({},0,0,.1f,upperAmmo+1).valid,
          "disconnected ammunition and direct cross-floor steering release movement");
    upperAmmo[1].cooldown=1;upperAmmo[2].kind=0;
    check(!nearestRoutedAmmoPickup(medicalRamp,{},upperAmmo,3),
          "route connectivity cannot make cooling ammunition or health a resupply goal");
    Pickup localAmmo{204,{0,0,1},2,true,0};NavigationState localAmmoState;
    Input localAmmoInput=approachRoutedAmmoPickup(medicalRamp,{},0,0,.1f,&localAmmo,100,localAmmoState);
    check(localAmmoInput.valid&&localAmmoInput.resupply&&!localAmmoInput.navigating&&localAmmoInput.pickup==204,
          "same-floor routed ammunition keeps its existing direct approach behavior");
    if(argc>1){
        FILE* stream=nullptr;fopen_s(&stream,argv[1],"rb");NavigationGraph exported;
        check(stream&&readNavigationGraph(stream,exported),"the real exported graph passes the native binary reader");
        fclose(stream);
        Point spawns[]={{.629f,8.96f,-17.907f},{-8.83f,8.96f,-16.947f},
                        {9.58f,8.96f,-16.758f},{-17.372f,8.96f,-20.707f}};
        for(auto spawn:spawns){
            auto path=navigationRoute(exported,spawn,{0,.705f,48});
            check(path.size()>70,"an observed native spawn has a supported route onto the lower ramp");
            NavigationState state;Point next{};
            check(navigationWaypoint(exported,spawn,{0,.705f,48},100,state,next)&&
                  horizontalSquared(spawn,next)<=9.f&&std::fabs(spawn.y-next.y)<1.5f,
                  "the real route starts with a local path point at the observed player height");
        }
        auto medicalRoute=navigationRoute(exported,woundedOrigin,{50.610f,8.970f,-2.670f});
        check(medicalRoute.size()>5,"the observed wounded east-side position has a supported route to a native medical spawn");
        NavigationState medicalState;Point medicalWaypoint{};
        check(navigationWaypoint(exported,woundedOrigin,{50.610f,8.970f,-2.670f},100,medicalState,medicalWaypoint)&&
              horizontalSquared(woundedOrigin,medicalWaypoint)<=9.f,
              "the observed medical route begins with a local supported movement point");
        Point lowerWounded={4.768f,.487f,49.029f};Pickup upperMedical{105,{.570f,8.970f,-22.980f},0,true,0};
        auto crossFloorMedical=navigationRoute(exported,lowerWounded,upperMedical.position);
        check(crossFloorMedical.size()>90&&nearestRoutedHealthPickup(exported,lowerWounded,&upperMedical,1)==&upperMedical,
              "the captured lower-floor wound has a real graph route to its observed upper medical spawn");
        NavigationState capturedMedicalState;
        auto capturedMedicalInput=approachRoutedHealthPickup(exported,lowerWounded,0,0,.1f,&upperMedical,100,capturedMedicalState);
        check(capturedMedicalInput.valid&&capturedMedicalInput.navigating&&capturedMedicalInput.pickup==105&&
              horizontalSquared(lowerWounded,capturedMedicalInput.waypoint)<=9.f&&
              std::fabs(capturedMedicalInput.waypoint.y-lowerWounded.y)<1.5f,
              "the captured cross-floor medical input begins locally instead of steering through the upper floor");
        Point routedAmmoOrigin={6.274f,5.845f,24.347f};
        Pickup capturedAmmo{0x1EA42B48u,{-.530f,9.250f,-6.110f},8,true,0};
        check(!nearestNativeAmmoPickup(routedAmmoOrigin,&capturedAmmo,1)&&
              !approachAmmoPickup(routedAmmoOrigin,0,0,.1f,&capturedAmmo).valid,
              "the captured 3.405-metre height gap remains outside direct native ammo collection");
        auto capturedAmmoRoute=navigationRoute(exported,routedAmmoOrigin,capturedAmmo.position);
        check(capturedAmmoRoute.size()>30&&
              nearestRoutedAmmoPickup(exported,routedAmmoOrigin,&capturedAmmo,1)==&capturedAmmo,
              "the captured 31.207-metre kind-eight target is selected through the real graph route");
        NavigationState capturedAmmoState;
        auto capturedAmmoInput=approachRoutedAmmoPickup(exported,routedAmmoOrigin,0,0,.1f,&capturedAmmo,100,capturedAmmoState);
        check(capturedAmmoInput.valid&&capturedAmmoInput.resupply&&!capturedAmmoInput.healing&&
              capturedAmmoInput.navigating&&capturedAmmoInput.pickup==0x1EA42B48u&&
              horizontalSquared(routedAmmoOrigin,capturedAmmoInput.waypoint)<=9.f&&
              std::fabs(capturedAmmoInput.waypoint.y-routedAmmoOrigin.y)<1.5f&&
              !capturedAmmoInput.fire&&!capturedAmmoInput.reload,
              "the captured kind-eight route starts with a local waypoint and preserves native pickup identity");
    }
    if(argc>2){
        FILE* stream=nullptr;fopen_s(&stream,argv[2],"rb");
        check(stream!=nullptr,"the unchanged real collision export is available for the native slide regression");
        char header[72]{};unsigned count=0;
        check(std::fread(header,1,sizeof(header),stream)==sizeof(header)&&
              std::memcmp(header,"CQM1",4)==0,"the real collision export retains its native QA format");
        std::memcpy(&count,header+4,sizeof(count));std::vector<CollisionTriangle> triangles(count);
        check(count==7728&&std::fread(triangles.data(),sizeof(CollisionTriangle),count,stream)==count,
              "the native slide regression reads all original Sky Castle collision triangles");
        std::fclose(stream);
        Point origin={5.7677f,6.0038f,23.6142f};Input right{};right.valid=true;right.right=true;
        Point direction=nativeMovementDirection(right,273.1f);EvasionCorridor oldPlan{origin,direction,8,true};
        check(supportedEvasion(origin,direction,triangles.data(),triangles.size()),
              "the observed seat0 nominal path reproduces the old entry approval on real geometry");
        check(!supportedRemainingEvasion(oldPlan,{5.9784f,5.9566f,23.8319f},direction,triangles.data(),triangles.size(),remainingEvasion)&&
              !supportedRemainingEvasion(oldPlan,{6.0548f,5.9276f,23.9654f},direction,triangles.data(),triangles.size(),remainingEvasion),
              "both observed seat0 native slides still reject the unsupported far-side ramp body margins");
        auto alternative=supportedAutomaticEvasion(origin,273.1f,triangles.data(),triangles.size(),false);
        check(!planEvasionCorridor(origin,direction,triangles.data(),triangles.size()).valid&&!alternative.valid,
              "the real failing corner with no supported alternate corridor defers E until ordinary movement reaches support");
        Point boundary={2.289f,.003f,60.279f};Input outward{};outward.valid=true;outward.forward=true;
        auto inward=guardSupportedMovement(outward,boundary,0,triangles.data(),triangles.size());
        Point inwardDirection=nativeMovementDirection(inward,0);
        check(!supportedMovement(boundary,{0,0,1},triangles.data(),triangles.size())&&
              inward.groundClipped&&inwardDirection.z<0&&
              supportedMovement(boundary,inwardDirection,triangles.data(),triangles.size()),
              "the observed seat2 boundary selects real inward support instead of withholding every movement key");
        Point lastMotion={2.5172f,.0031f,60.1582f};outward.forward=false;outward.backward=true;
        auto lastMotionSafe=guardSupportedMovement(outward,lastMotion,198.499f,triangles.data(),triangles.size());
        Point lastMotionDirection=nativeMovementDirection(lastMotionSafe,198.499f);
        check(lastMotionSafe.groundClipped&&lastMotionDirection.z<0&&
              supportedMovement(lastMotion,lastMotionDirection,triangles.data(),triangles.size()),
              "the last observed seat2 motion pose can redirect an outward retreat onto the real floor");
    }
    std::printf("Cooperative natural input checks passed=%u\n",checks);return 0;
}
