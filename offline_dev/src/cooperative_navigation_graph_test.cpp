#include "cooperative_navigation.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace reborn::cooperativeqa;

static bool parseFloat(const char* value,float& result) {
    char* end=nullptr;result=std::strtof(value,&end);
    return end&&*end=='\0'&&std::isfinite(result);
}

int main(int argc,char** argv) {
    if(argc!=10) {
        std::fprintf(stderr,"usage: graph-test <file> <source-sha256> <sx> <sy> <sz> <gx> <gy> <gz> <spacing>\n");
        return 2;
    }
    Point start{},goal{};float expectedSpacing=0;
    if(!parseFloat(argv[3],start.x)||!parseFloat(argv[4],start.y)||!parseFloat(argv[5],start.z)||
       !parseFloat(argv[6],goal.x)||!parseFloat(argv[7],goal.y)||!parseFloat(argv[8],goal.z)||
       !parseFloat(argv[9],expectedSpacing))return 2;
    FILE* stream=nullptr;
    if(fopen_s(&stream,argv[1],"rb")||!stream) {
        std::fprintf(stderr,"graph file could not be opened\n");return 3;
    }
    NavigationGraph graph;bool loaded=readNavigationGraph(stream,graph,argv[2]);std::fclose(stream);
    if(!loaded||graph.spacing!=expectedSpacing) {
        std::fprintf(stderr,"native graph reader rejected the graph or spacing\n");return 4;
    }
    auto path=navigationRoute(graph,start,goal);
    if(path.empty()) {std::fprintf(stderr,"no native route between the observed points\n");return 5;}
    for(std::size_t i=1;i<path.size();++i) {
        const auto& node=graph.nodes[path[i-1]];bool linked=false;
        for(std::uint32_t j=0;j<node.count;++j)
            if(graph.edges[node.first+j]==path[i]){linked=true;break;}
        if(!linked){std::fprintf(stderr,"route contains a non-edge hop\n");return 6;}
    }
    Point first=graph.nodes[path.front()].position,last=graph.nodes[path.back()].position;
    float startError=horizontalSquared(first,start),goalError=horizontalSquared(last,goal);
    if(startError>6.25f||goalError>6.25f||std::fabs(first.y-start.y)>1.5f||std::fabs(last.y-goal.y)>1.5f) {
        std::fprintf(stderr,"route endpoints are outside native node-selection bounds\n");return 7;
    }
    std::printf("native_graph_read=1 nodes=%zu edges=%zu spacing=%.2f route_nodes=%zu start_error=%.3f goal_error=%.3f\n",
        graph.nodes.size(),graph.edges.size(),graph.spacing,path.size(),std::sqrt(startError),std::sqrt(goalError));
    return 0;
}
