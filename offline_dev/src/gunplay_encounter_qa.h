#pragma once
#include "cooperative_visibility.h"

namespace reborn::gunplayqa {
using cooperativeqa::CollisionTriangle;
using cooperativeqa::Point;
struct Encounter {
    Point actor{};
    unsigned direction=0;
    bool valid=false;
};
inline bool weaponLineClear(Point origin,Point target,const CollisionTriangle* triangles,std::size_t count) {
    using namespace cooperativeqa;
    if(!finite(origin)||!finite(target)||!triangles||!count)return false;
    for(std::size_t i=0;i<count;++i)if(segmentIntersects(origin,target,triangles[i]))return false;
    return true;
}
inline bool supportedFoot(Point actor,const CollisionTriangle* triangles,std::size_t count,float& ground) {
    using namespace cooperativeqa;
    if(!supportedHeight(actor,triangles,count,ground,1.2f))return false;
    for(Point offset:{Point{.5f,0,0},Point{-.5f,0,0},Point{0,0,.5f},Point{0,0,-.5f}}){
        Point edge={actor.x+offset.x,ground,actor.z+offset.z};float height=0;
        if(!supportedHeight(edge,triangles,count,height,.25f))return false;
    }
    return true;
}
inline Encounter supportedEncounter(Point target,float distance,const CollisionTriangle* triangles,std::size_t count) {
    using namespace cooperativeqa;
    if(!finite(target)||!std::isfinite(distance)||distance<1.5f||distance>30.f)return {};
    for(unsigned direction=0;direction<64;++direction){
        float angle=(float)direction*.09817477042468103f;
        Point actor={target.x+std::sin(angle)*distance,target.y,target.z-std::cos(angle)*distance};
        float ground=0;
        if(!supportedHeight(actor,triangles,count,ground,2.f))continue;
        actor.y=ground+.05f;
        if(!supportedFoot(actor,triangles,count,ground)||staticOccluded(actor,target,triangles,count))continue;
        // Eye clearance alone can overlook the low wall in front of the muzzle.
        bool clear=true;
        for(float height:{.65f,.85f,1.2f})
            if(!weaponLineClear({actor.x,actor.y+height,actor.z},
                {target.x,target.y+.7f,target.z},triangles,count)){clear=false;break;}
        if(!clear)continue;
        return {actor,direction,true};
    }
    return {};
}
}
