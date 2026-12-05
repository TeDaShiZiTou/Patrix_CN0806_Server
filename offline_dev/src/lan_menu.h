#pragma once
#include "../lan/wire.h"
#include "local_pvp.h"
#include <atomic>
#include <set>
#include <thread>
#include <objidl.h>
#include <gdiplus.h>
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"gdiplus.lib")
#pragma comment(lib,"ole32.lib")

namespace reborn::lan {
struct MenuSelection { bool host=false,offline=false; unsigned port=31415; std::wstring endpoint; };
inline bool menuPort(const wchar_t* text,unsigned& port) {
    if(!text || !*text)return false;
    unsigned value=0;
    for(const wchar_t* p=text;*p;++p){if(*p<L'0' || *p>L'9')return false;value=value*10+unsigned(*p-L'0');if(value>65535)return false;}
    if(!value)return false;port=value;return true;
}
inline bool menuEndpoint(const std::wstring& text) {
    auto colon=text.find(L':');if(colon==std::wstring::npos || text.find(L':',colon+1)!=std::wstring::npos)return false;
    unsigned port=0;IN_ADDR address={};
    return menuPort(text.c_str()+colon+1,port) && InetPtonW(AF_INET,text.substr(0,colon).c_str(),&address)==1;
}
inline std::vector<std::wstring> discoverMenuHosts(unsigned port,std::atomic<bool>& cancelled) {
    std::set<std::wstring> hosts;
    if(!startup())return {};
    SOCKET probe=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(probe==INVALID_SOCKET)return {};
    BOOL yes=TRUE;DWORD timeout=100;
    setsockopt(probe,SOL_SOCKET,SO_BROADCAST,(char*)&yes,sizeof(yes));
    setsockopt(probe,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,sizeof(timeout));
    DiscoveryQuery query={discoveryMagic,version,pvp::version};
    sockaddr_in destination={};destination.sin_family=AF_INET;destination.sin_port=htons((u_short)port);
    const DWORD addresses[]={INADDR_BROADCAST,INADDR_LOOPBACK};
    for(DWORD address:addresses){
        destination.sin_addr.s_addr=htonl(address);
        sendto(probe,(const char*)&query,sizeof(query),0,(sockaddr*)&destination,sizeof(destination));
    }
    ULONGLONG deadline=GetTickCount64()+1400;
    while(!cancelled && GetTickCount64()<deadline){
        BYTE bytes[64]={};sockaddr_in sender={};int length=sizeof(sender);
        int received=recvfrom(probe,(char*)bytes,sizeof(bytes),0,(sockaddr*)&sender,&length);
        if(received!=sizeof(DiscoveryReply))continue;
        DiscoveryReply reply={};memcpy(&reply,bytes,sizeof(reply));
        if(reply.magic!=discoveryMagic || reply.version!=version || reply.pvpVersion!=pvp::version ||
           !reply.port || reply.port>65535 || ntohs(sender.sin_port)!=reply.port || reply.maxPlayers!=maxPvpPlayers)continue;
        wchar_t address[64]={};
        if(InetNtopW(AF_INET,&sender.sin_addr,address,_countof(address)))hosts.insert(std::wstring(address)+L":"+std::to_wstring(reply.port));
    }
    closesocket(probe);return {hosts.begin(),hosts.end()};
}
#include "lan_menu_view.h"
}
