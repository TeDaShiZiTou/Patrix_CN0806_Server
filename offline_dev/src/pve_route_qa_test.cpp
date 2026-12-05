#include "pve_route_qa.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <initializer_list>
using namespace reborn::pveqa;
static unsigned checks;
static void check(bool value,const char* message) {
    ++checks;if(!value){std::fprintf(stderr,"FAIL %s\n",message);std::exit(1);}
}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    FILE* file=nullptr;if(fopen_s(&file,argv[1],"r") || !file)return 2;
    Point portals[33]={};
    for(auto& p:portals)if(fscanf_s(file,"%f %f %f",&p.x,&p.y,&p.z)!=3){std::fclose(file);return 2;}
    std::fclose(file);
    for(int i=0;i<12;++i) {
        check(region(portals[entrances[i]],portals,33)==-1,"city entrance");
        for(float y:{.35f,22.45f,38.5f,56.2f,69.53f}) {
            Point p=portals[21+i];p.y=y;
            check(region(p,portals,33)==i,"palace floor classification");
        }
        check(nextPortal(-1,i)==entrances[i],"city departure");
        check(nextPortal(i,-1)==21+i,"palace return");
        check(nextPortal(i,i)==-1,"same palace");
        for(int j=0;j<12;++j)if(i!=j)check(nextPortal(i,j)==21+i,"cross palace first leg");
    }
    for(int i=9;i<=14;++i)check(region(portals[i],portals,33)==8,"Sagittarius local portals");
    for(int i=18;i<=20;++i)check(region(portals[i],portals,33)==11,"Pisces local portals");
    check(region({-29,38,-39},portals,33)==-1,"city center");
    check(region({},nullptr,33)==-2,"missing layout");
    check(region({},portals,32)==-2,"wrong scene shape");
    check(region({0,std::numeric_limits<float>::quiet_NaN(),0},portals,33)==-2,"invalid position");
    for(int i:{-5,-2,12,33}){check(nextPortal(i,0)==-1,"invalid origin");check(nextPortal(0,i)==-1,"invalid destination");}
    std::printf("%u route checks passed\n",checks);return 0;
}
