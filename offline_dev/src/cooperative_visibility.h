#pragma once
#include "cooperative_natural_input.h"
#include <algorithm>

namespace reborn::cooperativeqa {
struct CollisionTriangle { Point a,b,c; };
static_assert(sizeof(CollisionTriangle)==36,"QA collision file stores nine little-endian floats per triangle");
inline Point subtract(Point a,Point b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Point cross(Point a,Point b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float dot(Point a,Point b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline bool segmentIntersects(Point start,Point end,const CollisionTriangle& tri) {
    if(!finite(start)||!finite(end)||!finite(tri.a)||!finite(tri.b)||!finite(tri.c))return true;
    const Point low={(std::min)(start.x,end.x),(std::min)(start.y,end.y),(std::min)(start.z,end.z)};
    const Point high={(std::max)(start.x,end.x),(std::max)(start.y,end.y),(std::max)(start.z,end.z)};
    if((std::max)({tri.a.x,tri.b.x,tri.c.x})<low.x||(std::min)({tri.a.x,tri.b.x,tri.c.x})>high.x||
       (std::max)({tri.a.y,tri.b.y,tri.c.y})<low.y||(std::min)({tri.a.y,tri.b.y,tri.c.y})>high.y||
       (std::max)({tri.a.z,tri.b.z,tri.c.z})<low.z||(std::min)({tri.a.z,tri.b.z,tri.c.z})>high.z)return false;
    const Point direction=subtract(end,start),edge1=subtract(tri.b,tri.a),edge2=subtract(tri.c,tri.a);
    const Point h=cross(direction,edge2);const float determinant=dot(edge1,h);
    if(std::fabs(determinant)<1e-7f)return false;
    const float inverse=1.0f/determinant;const Point s=subtract(start,tri.a);
    const float u=inverse*dot(s,h);if(u<0||u>1)return false;
    const Point q=cross(s,edge1);const float v=inverse*dot(direction,q);
    if(v<0||u+v>1)return false;
    const float fraction=inverse*dot(edge2,q);return fraction>0.001f&&fraction<0.999f;
}
inline bool staticOccluded(Point origin,Point target,const CollisionTriangle* triangles,std::size_t count) {
    if(!finite(origin)||!finite(target)||!triangles||!count)return true;
    origin.y+=1.2f;target.y+=1.0f;
    for(std::size_t i=0;i<count;++i)if(segmentIntersects(origin,target,triangles[i]))return true;
    return false;
}
inline bool supportedHeight(Point point,const CollisionTriangle* triangles,std::size_t count,float& height,
                            float maximumDifference=.9f) {
    if(!finite(point)||!triangles||!count)return false;
    bool found=false;float best=maximumDifference;
    for(std::size_t i=0;i<count;++i){const auto& triangle=triangles[i];
        if(point.x<(std::min)({triangle.a.x,triangle.b.x,triangle.c.x})||
           point.x>(std::max)({triangle.a.x,triangle.b.x,triangle.c.x})||
           point.z<(std::min)({triangle.a.z,triangle.b.z,triangle.c.z})||
           point.z>(std::max)({triangle.a.z,triangle.b.z,triangle.c.z}))continue;
        Point normal=cross(subtract(triangle.b,triangle.a),subtract(triangle.c,triangle.a));
        if(normal.y<=0||normal.y*normal.y<.5184f*dot(normal,normal))continue;
        float determinant=(triangle.b.z-triangle.c.z)*(triangle.a.x-triangle.c.x)+
                          (triangle.c.x-triangle.b.x)*(triangle.a.z-triangle.c.z);
        if(std::fabs(determinant)<1e-7f)continue;
        float u=((triangle.b.z-triangle.c.z)*(point.x-triangle.c.x)+
                 (triangle.c.x-triangle.b.x)*(point.z-triangle.c.z))/determinant;
        float v=((triangle.c.z-triangle.a.z)*(point.x-triangle.c.x)+
                 (triangle.a.x-triangle.c.x)*(point.z-triangle.c.z))/determinant;
        if(u<-.00001f||v<-.00001f||u+v>1.00001f)continue;
        float candidate=u*triangle.a.y+v*triangle.b.y+(1-u-v)*triangle.c.y;
        float distance=std::fabs(candidate-point.y);
        if(distance<=best){best=distance;height=candidate;found=true;}
    }
    return found;
}
inline Point nativeMovementDirection(const Input& input,float yaw) {
    float forward=(input.forward?1.f:0.f)-(input.backward?1.f:0.f);
    float right=(input.right?1.f:0.f)-(input.left?1.f:0.f);
    float length=std::sqrt(forward*forward+right*right);if(length<.1f)return {};
    yaw*=.017453292519943295f;
    return {(std::sin(yaw)*forward+std::cos(yaw)*right)/length,0,
            (std::cos(yaw)*forward-std::sin(yaw)*right)/length};
}
inline bool supportedMovement(Point origin,Point direction,const CollisionTriangle* triangles,std::size_t count) {
    float current=0;if(!supportedHeight(origin,triangles,count,current,1.2f))return false;
    // Sample the next native movement interval and the two body edges. Facing
    // the enemy while strafing or recovering must not steer over an unmodeled
    // map boundary. These queries never write position or collision state.
    for(float distance:{.4f,.9f}){
        Point center={origin.x+direction.x*distance,current,origin.z+direction.z*distance};float ground=0;
        if(!supportedHeight(center,triangles,count,ground,.8f))return false;
        for(float offset:{-.4f,.4f}){
            Point edge={center.x+direction.z*offset,ground,center.z-direction.x*offset};float margin=0;
            if(!supportedHeight(edge,triangles,count,margin,.4f))return false;
        }
    }
    return true;
}
inline Input guardSupportedMovement(Input input,Point origin,float yaw,const CollisionTriangle* triangles,std::size_t count) {
    if(!input.valid||!finite(origin)||!std::isfinite(yaw))return input;
    Point wanted=nativeMovementDirection(input,yaw);if(dot(wanted,wanted)<.1f)return input;
    if(supportedMovement(origin,wanted,triangles,count))return input;
    Input chosen=input;chosen.forward=chosen.backward=chosen.left=chosen.right=false;chosen.groundClipped=true;
    // A floor boundary can leave only sideways or reverse travel supported.
    // Prefer the closest safe direction even when it opposes the combat goal;
    // merely releasing the keys cannot steer an actor back onto the floor.
    float score=-2.f;
    for(unsigned mask:{1u,9u,8u,12u,4u,6u,2u,3u}){
        Input candidate=input;candidate.forward=(mask&1)!=0;candidate.left=(mask&2)!=0;
        candidate.backward=(mask&4)!=0;candidate.right=(mask&8)!=0;
        Point direction=nativeMovementDirection(candidate,yaw);float alignment=dot(direction,wanted);
        if(alignment<=score||!supportedMovement(origin,direction,triangles,count))continue;
        score=alignment;chosen.forward=candidate.forward;chosen.backward=candidate.backward;
        chosen.left=candidate.left;chosen.right=candidate.right;
    }
    return chosen;
}
inline bool supportedEvasion(Point origin,Point direction,const CollisionTriangle* triangles,std::size_t count,
                             float distance=8.f) {
    if(!finite(origin)||!finite(direction)||!std::isfinite(distance)||distance<=0||distance>12.f)return false;
    float length=std::sqrt(direction.x*direction.x+direction.z*direction.z);
    if(length<.9f||length>1.1f)return false;
    float ground=0;if(!supportedHeight(origin,triangles,count,ground,.6f))return false;
    // Check the whole starting foot before the first native step. A future
    // sample can be clear while the actor's starting body overhangs an edge.
    for(Point margin:{Point{.55f,0,0},Point{-.55f,0,0},Point{0,0,.55f},Point{0,0,-.55f}}){
        Point edge={origin.x+margin.x,origin.y,origin.z+margin.z};float height=0;
        if(!supportedHeight(edge,triangles,count,height,.4f))return false;
    }
    // The native E action can travel farther than one walking sample. Check
    // the entire proposed corridor, including body margins and intermediate
    // holes, before delivering the key. This never moves the native actor.
    unsigned steps=(unsigned)std::ceil(distance/.35f);
    for(unsigned step=1;step<=steps;++step){
        float travel=distance*(float)step/(float)steps;
        Point center={origin.x+direction.x*travel,ground,origin.z+direction.z*travel};float next=0;
        if(!supportedHeight(center,triangles,count,next,.4f))return false;
        for(float margin:{-.5f,.5f}){
            Point edge={center.x+direction.z*margin,next,center.z-direction.x*margin};float height=0;
            if(!supportedHeight(edge,triangles,count,height,.25f))return false;
        }
        ground=next;
    }
    return true;
}
struct EvasionCorridor {
    Point origin{},direction{};
    float metres=0;
    bool valid=false;
};
inline EvasionCorridor planEvasionCorridor(Point origin,Point direction,const CollisionTriangle* triangles,
                                         std::size_t count,float metres=8.f) {
    EvasionCorridor plan{};
    if(!finite(direction)||std::fabs(direction.y)>.001f||std::fabs(dot(direction,direction)-1.f)>.001f||
       !supportedEvasion(origin,direction,triangles,count,metres))return plan;
    Point end={origin.x+direction.x*metres,origin.y,origin.z+direction.z*metres};
    if(staticOccluded(origin,end,triangles,count))return plan;
    // Native collision can slide an actor sideways inside the existing .5m
    // deviation limit. Reserve that travel before entry, with the same full
    // foot, body and wall checks. A nominally clear centre line alone is not
    // sufficient to keep the actual remaining corridor supported.
    for(float offset:{-.5f,-.25f,.25f,.5f}){
        Point shifted={origin.x+direction.z*offset,origin.y,origin.z-direction.x*offset};
        Point shiftedEnd={shifted.x+direction.x*metres,shifted.y,shifted.z+direction.z*metres};
        if(!supportedEvasion(shifted,direction,triangles,count,metres)||
           staticOccluded(shifted,shiftedEnd,triangles,count))return plan;
    }
    return {origin,direction,metres,true};
}
inline bool supportedRemainingEvasion(const EvasionCorridor& plan,Point origin,Point direction,
        const CollisionTriangle* triangles,std::size_t count,float& remaining) {
    remaining=0;
    if(!plan.valid||!finite(plan.origin)||!finite(plan.direction)||!finite(origin)||!finite(direction)||
       !std::isfinite(plan.metres)||plan.metres<=0||plan.metres>12.f||
       std::fabs(plan.direction.y)>.001f||std::fabs(direction.y)>.001f||
       std::fabs(dot(plan.direction,plan.direction)-1.f)>.001f||std::fabs(dot(direction,direction)-1.f)>.001f)return false;
    Point displacement=subtract(origin,plan.origin);
    float alignment=dot(direction,plan.direction),progress=dot(displacement,plan.direction);
    float sideways=displacement.x*plan.direction.z-displacement.z*plan.direction.x;
    if(alignment<.999f||progress<-.5f||std::fabs(sideways)>.5f)return false;
    // Keep the original terminal plane fixed. A new sample must not extend
    // it another eight metres from the actor's updated position.
    remaining=(plan.metres-progress)/alignment;
    if(!std::isfinite(remaining)||remaining<=.9f||remaining>12.f||
       !supportedEvasion(origin,direction,triangles,count,remaining))return false;
    Point end={origin.x+direction.x*remaining,origin.y,origin.z+direction.z*remaining};
    return !staticOccluded(origin,end,triangles,count);
}
inline int nativeParryMovementAction(Point movement) {
    if(!finite(movement))return -1;
    // Original player selector 208B8..20987: X precedes Z. These are native
    // animation IDs, whose names cannot be treated as WASD labels.
    if(movement.x>.001f)return 9;if(movement.x<-.001f)return 11;
    if(movement.z>.001f)return 13;if(movement.z<-.001f)return 12;return 15;
}
struct NativeGroundQuery {
    bool known=false;
    unsigned char query1C=0,query44=0;
};
inline bool nativeFlatEvasionReady(NativeGroundQuery ground) {
    // Native 24203 takes query1C==0 away from the state4/action16 branch.
    // Keep the independently observed stable-floor combination; other flagged
    // combinations have not been verified for this QA input episode.
    return ground.known&&ground.query1C==0&&ground.query44==0;
}
inline bool settledAutomaticEvasion(bool previousValid,Point origin,Point previous,float movementX,float movementZ,
                                    NativeGroundQuery ground) {
    if(!previousValid||!finite(origin)||!finite(previous)||!nativeFlatEvasionReady(ground)||
       !std::isfinite(movementX)||!std::isfinite(movementZ)||std::fabs(movementX)>.001f||std::fabs(movementZ)>.001f)return false;
    Point delta=subtract(origin,previous);
    return dot(delta,delta)<=.0004f;
}
inline bool automaticEvasionEligible(const Input& input,int health,int state,int mode,unsigned flag,int action,
                                     float pitch,float clock,float lastClock,unsigned seat,NativeGroundQuery ground) {
    return input.valid&&input.target!=0xffffffffu&&!input.resupply&&!input.navigating&&
        nativeFlatEvasionReady(ground)&&
        health>0&&state==0&&mode==0&&flag==0&&action!=14&&action!=10&&action!=26&&!(action>=31&&action<=35)&&
        std::isfinite(input.distance)&&input.distance<=18.f&&std::fabs(input.verticalDifference)<=6.f&&
        std::fabs(input.yawError)<=12.f&&std::isfinite(pitch)&&std::fabs(pitch)<=25.f&&
        std::isfinite(clock)&&clock>=0&&(lastClock<0||clock-lastClock>=6.f+.3f*(float)seat);
}
inline Input supportedAutomaticEvasion(Point origin,float yaw,const CollisionTriangle* triangles,std::size_t count,bool leftFirst) {
    Input idle{};if(!finite(origin)||!std::isfinite(yaw))return idle;
    Input forward{};forward.forward=true;Point facing=nativeMovementDirection(forward,yaw);
    Point front={origin.x+2.f*facing.x,origin.y,origin.z+2.f*facing.z};
    // A nearby facing wall changes the original Special branch to wall mode.
    if(staticOccluded(origin,front,triangles,count))return idle;
    for(unsigned option=0;option<3;++option){
        Input candidate{};candidate.valid=true;
        if(option==2)candidate.backward=true;
        else{candidate.left=option==0?leftFirst:!leftFirst;candidate.right=!candidate.left;}
        Point direction=nativeMovementDirection(candidate,yaw);
        if(planEvasionCorridor(origin,direction,triangles,count).valid)return candidate;
    }
    return idle;
}
}
