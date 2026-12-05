#pragma once
#include <cmath>

namespace reborn::pveqa {
constexpr int entrances[12]={0,1,2,3,4,5,6,7,8,15,16,17};
struct Point { float x,y,z; };
inline float horizontalSquared(Point a,Point b) {
    float x=a.x-b.x,z=a.z-b.z;return x*x+z*z;
}
// Palace floors overlap the city's height range. Compare map anchors in XZ.
inline int region(Point position,const Point* portals,int count) {
    if(!portals || count!=33 || !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))return -2;
    float nearest=1e30f;int chosen=-2;
    for(int i=0;i<12;++i) {
        float city=horizontalSquared(position,portals[entrances[i]]);
        if(city<nearest){nearest=city;chosen=-1;}
        float palace=horizontalSquared(position,portals[21+i]);
        if(palace<nearest){nearest=palace;chosen=i;}
    }
    return chosen;
}
inline int nextPortal(int origin,int destination) {
    if(origin< -1 || destination< -1 || origin>11 || destination>11 || origin==destination)return -1;
    return origin==-1?entrances[destination]:21+origin;
}
}
