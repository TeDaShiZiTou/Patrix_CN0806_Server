#pragma once
#include "cooperative_natural_input.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <queue>
#include <vector>

namespace reborn::cooperativeqa {
struct NavigationNode { Point position;std::uint32_t first=0,count=0; };
static_assert(sizeof(NavigationNode)==20,"QA walking graph stores three floats and two integers");
struct NavigationGraph {
    std::vector<NavigationNode> nodes;
    std::vector<std::uint32_t> edges;
    float spacing=0;
};
inline bool readNavigationGraph(FILE* stream,NavigationGraph& graph,const char* expectedSourceHash=
    "89E4184FEFB345BAC2E88112377E52E6D87357E1512B40312B7BE72AAA08BA7F") {
    graph={};if(!stream)return false;
    char magic[4]={},source[65]={};std::uint32_t count=0,edges=0;float spacing=0;
    if(!expectedSourceHash||strlen(expectedSourceHash)!=64||fread(magic,1,4,stream)!=4||memcmp(magic,"CQN1",4)||
       fread(&count,4,1,stream)!=1||!count||count>200000||
       fread(&edges,4,1,stream)!=1||edges>count*32u||
       fread(source,1,64,stream)!=64||strcmp(source,expectedSourceHash)||
       fread(&spacing,4,1,stream)!=1||(spacing!=.75f&&spacing!=1.0f&&spacing!=1.5f))return false;
    NavigationGraph loaded;loaded.spacing=spacing;loaded.nodes.resize(count);loaded.edges.resize(edges);
    if(fread(loaded.nodes.data(),sizeof(NavigationNode),count,stream)!=count||
       fread(loaded.edges.data(),4,edges,stream)!=edges||fgetc(stream)!=EOF)return false;
    for(const auto& node:loaded.nodes)if(!finite(node.position)||node.first>edges||
        node.count>32||node.count>edges-node.first)return false;
    for(auto edge:loaded.edges)if(edge>=count)return false;
    graph=std::move(loaded);return true;
}
inline std::uint32_t nearestNavigationNode(const NavigationGraph& graph,Point point) {
    std::uint32_t selected=0xffffffffu;float score=1e30f;
    if(!finite(point))return selected;
    for(std::size_t i=0;i<graph.nodes.size();++i){
        Point position=graph.nodes[i].position;float dy=position.y-point.y;
        float horizontal=horizontalSquared(position,point);
        if(std::fabs(dy)>1.5f||horizontal>6.25f)continue;
        float distance=horizontal+4*dy*dy;
        if(distance<score){score=distance;selected=(std::uint32_t)i;}
    }
    return selected;
}
inline float navigationDistance(Point a,Point b) {
    float dy=a.y-b.y;return std::sqrt(horizontalSquared(a,b)+dy*dy);
}
inline std::vector<std::uint32_t> navigationRoute(const NavigationGraph& graph,Point origin,Point goal) {
    const std::uint32_t source=nearestNavigationNode(graph,origin),target=nearestNavigationNode(graph,goal);
    if(source==0xffffffffu||target==0xffffffffu)return {};
    struct Entry {float estimated,cost;std::uint32_t node;};
    struct Greater {bool operator()(const Entry& a,const Entry& b)const{return a.estimated>b.estimated;}};
    std::priority_queue<Entry,std::vector<Entry>,Greater> queue;
    std::vector<float> costs(graph.nodes.size(),(std::numeric_limits<float>::infinity)());
    std::vector<std::uint32_t> previous(graph.nodes.size(),0xffffffffu);
    costs[source]=0;queue.push({0,0,source});
    while(!queue.empty()){
        Entry entry=queue.top();queue.pop();if(entry.cost>costs[entry.node])continue;
        if(entry.node==target){
            std::vector<std::uint32_t> result;
            for(auto node=target;node!=0xffffffffu;node=previous[node])result.push_back(node);
            std::reverse(result.begin(),result.end());return result;
        }
        const NavigationNode& current=graph.nodes[entry.node];
        for(std::uint32_t i=0;i<current.count;++i){
            std::uint32_t neighbor=graph.edges[current.first+i];
            float cost=entry.cost+navigationDistance(current.position,graph.nodes[neighbor].position);
            if(cost>=costs[neighbor])continue;
            costs[neighbor]=cost;previous[neighbor]=entry.node;
            queue.push({cost+navigationDistance(graph.nodes[neighbor].position,graph.nodes[target].position),cost,neighbor});
        }
    }
    return {};
}
struct NavigationState {
    std::vector<std::uint32_t> path;
    std::size_t cursor=0;
    Point goal{};std::uint32_t plannedAt=0;bool attempted=false;
};
inline bool navigationWaypoint(const NavigationGraph& graph,Point origin,Point goal,std::uint32_t now,
                               NavigationState& state,Point& waypoint) {
    if(!finite(origin)||!finite(goal)||graph.nodes.empty()){state={};return false;}
    bool goalChanged=horizontalSquared(goal,state.goal)>9.f||std::fabs(goal.y-state.goal.y)>.75f;
    bool offRoute=state.cursor<state.path.size()&&
        (horizontalSquared(origin,graph.nodes[state.path[state.cursor]].position)>16.f||
         std::fabs(origin.y-graph.nodes[state.path[state.cursor]].position.y)>2.f);
    bool retry=state.path.empty()&&(std::uint32_t)(now-state.plannedAt)>=1500u;
    if(!state.attempted||retry||((goalChanged||offRoute)&&(std::uint32_t)(now-state.plannedAt)>=750u)){
        state.path=navigationRoute(graph,origin,goal);state.cursor=0;
        state.goal=goal;state.plannedAt=now;state.attempted=true;
    }
    while(state.cursor<state.path.size()){
        Point next=graph.nodes[state.path[state.cursor]].position;
        if(horizontalSquared(origin,next)>.3025f||std::fabs(origin.y-next.y)>1.f)break;
        ++state.cursor;
    }
    if(state.cursor>=state.path.size())return false;
    std::size_t look=state.cursor;
    // Extend only along the same straight graph run. Corners retain their
    // validated intermediate point instead of cutting across an obstacle.
    if(look>0){
        Point previous=graph.nodes[state.path[look-1]].position;
        Point current=graph.nodes[state.path[look]].position;
        float dx=current.x-previous.x,dz=current.z-previous.z;
        while(look+1<state.path.size()){
            Point next=graph.nodes[state.path[look+1]].position;
            float nx=next.x-current.x,nz=next.z-current.z;
            if(std::fabs(dx*nz-dz*nx)>.001f||dx*nx+dz*nz<=0||horizontalSquared(origin,next)>9.f)break;
            ++look;current=next;
        }
    }
    // Commit the selected straight-run point. Otherwise the player can reach
    // this lookahead while cursor still names an intermediate point behind it,
    // leaving movement idle forever at the same returned waypoint.
    state.cursor=look;waypoint=graph.nodes[state.path[look]].position;return true;
}
inline Input moveTowardWaypoint(Input input,Point origin,float yaw,Point waypoint) {
    if(!input.valid||!finite(origin)||!finite(waypoint)||!std::isfinite(yaw))return input;
    float dx=waypoint.x-origin.x,dz=waypoint.z-origin.z;
    float angle=angleDifference(std::atan2(dx,dz)*57.29577951308232f,yaw)*.017453292519943295f;
    input.forward=input.backward=input.left=input.right=false;
    if(dx*dx+dz*dz>.04f){
        float forward=std::cos(angle),right=std::sin(angle);
        input.forward=forward>.3826835f;input.backward=forward<-.3826835f;
        input.right=right>.3826835f;input.left=right<-.3826835f;
    }
    input.navigating=true;input.waypoint=waypoint;return input;
}
inline const Pickup* nearestRoutedSupplyPickup(const NavigationGraph& graph,Point origin,
                                               const Pickup* pickups,std::size_t count,bool healing) {
    if(const Pickup* local=nearestNativeSupplyPickup(origin,pickups,count,healing))return local;
    if(!finite(origin)||!pickups)return nullptr;
    const Pickup* best=nullptr;float bestLength=1e30f;
    for(std::size_t i=0;i<count;++i){const Pickup& pickup=pickups[i];
        if(!activeSupplyPickup(pickup,healing))continue;
        // Keep the first native collision object at a shared spawn point.
        if(best&&horizontalSquared(best->position,pickup.position)<=.0625f&&
           std::fabs(best->position.y-pickup.position.y)<=.25f)continue;
        auto path=navigationRoute(graph,origin,pickup.position);
        if(path.empty())continue;
        float length=navigationDistance(origin,graph.nodes[path.front()].position)+
            navigationDistance(graph.nodes[path.back()].position,pickup.position);
        for(std::size_t step=1;step<path.size();++step)
            length+=navigationDistance(graph.nodes[path[step-1]].position,graph.nodes[path[step]].position);
        if(length<bestLength){best=&pickup;bestLength=length;}
    }
    return best;
}
inline const Pickup* nearestRoutedHealthPickup(const NavigationGraph& graph,Point origin,
                                              const Pickup* pickups,std::size_t count) {
    return nearestRoutedSupplyPickup(graph,origin,pickups,count,true);
}
inline const Pickup* nearestRoutedAmmoPickup(const NavigationGraph& graph,Point origin,
                                             const Pickup* pickups,std::size_t count) {
    return nearestRoutedSupplyPickup(graph,origin,pickups,count,false);
}
inline Input approachRoutedSupplyPickup(const NavigationGraph& graph,Point origin,float yaw,float pitch,
                                         float sensitivity,const Pickup* pickup,bool healing,
                                         std::uint32_t now,NavigationState& state) {
    if(!pickup||!activeSupplyPickup(*pickup,healing)||!finite(origin))return {};
    if(std::fabs(pickup->position.y-origin.y)<3.f)
        return approachSupplyPickup(origin,yaw,pitch,sensitivity,pickup,healing);
    Point waypoint{};
    if(!navigationWaypoint(graph,origin,pickup->position,now,state,waypoint))return {};
    return moveTowardWaypoint(supplyApproachInput(origin,yaw,pitch,sensitivity,pickup,healing),origin,yaw,waypoint);
}
inline Input approachRoutedHealthPickup(const NavigationGraph& graph,Point origin,float yaw,float pitch,
                                        float sensitivity,const Pickup* pickup,std::uint32_t now,NavigationState& state) {
    return approachRoutedSupplyPickup(graph,origin,yaw,pitch,sensitivity,pickup,true,now,state);
}
inline Input approachRoutedAmmoPickup(const NavigationGraph& graph,Point origin,float yaw,float pitch,
                                      float sensitivity,const Pickup* pickup,std::uint32_t now,NavigationState& state) {
    return approachRoutedSupplyPickup(graph,origin,yaw,pitch,sensitivity,pickup,false,now,state);
}
}
