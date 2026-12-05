#pragma once
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace reborn {
// The retail diagnostic path calls through EAX even when gameInit could not
// create a renderer. Both the lobby and match host load this same core.
inline bool guardRendererFailure(HMODULE module, FILE* output) {
    static HMODULE installed=nullptr;
    static BYTE* ownedTrampoline=nullptr;
    if(!module)return false;
    BYTE* base=(BYTE*)module;
    const BYTE expected[]={0x8b,0x10,0x8b,0xc8,0x8b,0x42,0x30};
    BYTE* site=base+0x375c6;
    if(installed==module && ownedTrampoline && site[0]==0xe9 &&
       *(DWORD*)(site+1)==(DWORD)(ownedTrampoline-(site+5)) && site[5]==0x90 && site[6]==0x90)return true;
    if(memcmp(site,expected,sizeof(expected))) {
        if(output){fprintf(output,"renderer failure guard: unsupported instructions\n");fflush(output);}
        return false;
    }
    BYTE* trampoline=(BYTE*)VirtualAlloc(nullptr,20,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!trampoline)return false;
    const BYTE guard[]={0x85,0xc0,0x0f,0x84,0,0,0,0,0x8b,0x10,0x8b,0xc8,0x8b,0x42,0x30,0xe9,0,0,0,0};
    memcpy(trampoline,guard,sizeof(guard));
    *(DWORD*)(trampoline+4)=(DWORD)((base+0x375ef)-(trampoline+8));
    *(DWORD*)(trampoline+16)=(DWORD)((base+0x375cd)-(trampoline+20));
    DWORD old=0;
    if(!VirtualProtect(trampoline,20,PAGE_EXECUTE_READ,&old)) {VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    FlushInstructionCache(GetCurrentProcess(),trampoline,20);
    if(!VirtualProtect(site,sizeof(expected),PAGE_EXECUTE_READWRITE,&old)) {VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    BYTE jump[7]={0xe9,0,0,0,0,0x90,0x90};
    *(DWORD*)(jump+1)=(DWORD)(trampoline-(site+5));
    memcpy(site,jump,sizeof(jump));
    VirtualProtect(site,sizeof(jump),old,&old);
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(jump));
    installed=module;ownedTrampoline=trampoline;
    if(output){fprintf(output,"renderer failure guard installed at RVA 375c6\n");fflush(output);}
    return true;
}
}
