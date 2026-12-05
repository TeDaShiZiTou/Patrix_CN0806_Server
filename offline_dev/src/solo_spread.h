#pragma once
#include <windows.h>
#include <math.h>
#include <string.h>

namespace reborn { namespace solo {
class Spread {
    using Fire=char (__thiscall*)(void*,void*,void*,void*,int,int,int);
    using Bullet=int (__thiscall*)(void*,void*,void*,int);
    inline static Spread* installed=nullptr;
    BYTE* core=nullptr;
    Fire originalFire=nullptr;
    Bullet originalBullet=nullptr;
    struct Burst { DWORD index=0,time=0,count=0;float origin[3]={},direction[32][3]={};bool valid=false; } predicted;
    bool enabled=false,active=false,authority=false,matched=false,invalid=false;
    DWORD currentIndex=0,currentCount=0,expectedCount=0;
    static bool equal(const float* a,const float* b,float tolerance){for(int i=0;i<3;++i)if(!isfinite(a[i]) || !isfinite(b[i]) || fabsf(a[i]-b[i])>tolerance)return false;return true;}
    static bool shotgun(DWORD index){return index>=14 && index<=18;}
    static bool logicOnly(BYTE* weapon){
        void* scene=*(void**)(weapon+164);void* attrs=((void* (__thiscall*)(void*))(*(void***)scene)[288/4])(scene);
        return ((char (__thiscall*)(void*,const char*))(*(void***)attrs)[324/4])(attrs,"IRR_LogicOnly")!=0;
    }
    static void* detour(BYTE* target,void* replacement,const BYTE* expected,size_t size){
        if(memcmp(target,expected,size))return nullptr;
        BYTE* stub=(BYTE*)VirtualAlloc(nullptr,size+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);if(!stub)return nullptr;
        memcpy(stub,target,size);stub[size]=0xe9;*(DWORD*)(stub+size+1)=(DWORD)((target+size)-(stub+size+5));
        FlushInstructionCache(GetCurrentProcess(),stub,size+5);
        BYTE jump[16];memset(jump,0x90,sizeof(jump));jump[0]=0xe9;*(DWORD*)(jump+1)=(DWORD)((BYTE*)replacement-(target+5));DWORD old=0;
        if(size>sizeof(jump) || !VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(stub,0,MEM_RELEASE);return nullptr;}
        memcpy(target,jump,size);FlushInstructionCache(GetCurrentProcess(),target,size);VirtualProtect(target,size,old,&old);return stub;
    }
    static bool undo(BYTE* target,void* stub,size_t size){
        DWORD old=0;if(!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&old))return false;
        memcpy(target,stub,size);FlushInstructionCache(GetCurrentProcess(),target,size);VirtualProtect(target,size,old,&old);
        VirtualFree(stub,0,MEM_RELEASE);return true;
    }
    static char __fastcall fire(void* weapon,void*,void* output,void* recoil,void* origin,int transform,int state,int timestamp){
        Spread& s=*installed;s.begin((BYTE*)weapon,(float*)origin,timestamp);
        char result=s.originalFire(weapon,output,recoil,origin,transform,state,timestamp);s.finish(result!=0);return result;
    }
    static int __fastcall bullet(void* projectile,void*,void* origin,void* direction,int timestamp){
        Spread& s=*installed;s.projectile((BYTE*)projectile,(float*)origin,(float*)direction,timestamp);
        return s.originalBullet(projectile,origin,direction,timestamp);
    }
public:
    struct Event { bool authority,enabled,matched,applied;DWORD index,pellet,count;float original[3],direction[3]; };
    using Observer=void (*)(const Event&);
    Observer observer=nullptr;
    void enable(bool value){enabled=value;}
    void begin(BYTE* weapon,const float* origin,int timestamp){
        active=false;matched=false;invalid=false;currentCount=0;
        if(!weapon || !origin || *(DWORD*)(weapon+188)!=0 || !shotgun(*(DWORD*)(weapon+888))){predicted.valid=false;return;}
        authority=logicOnly(weapon);currentIndex=*(DWORD*)(weapon+888);
        expectedCount=~**(DWORD**)(weapon+932);
        if(expectedCount<2 || expectedCount>32 || !equal(origin,origin,0)){predicted.valid=false;return;}
        if(!authority && !timestamp){predicted={};predicted.index=currentIndex;predicted.time=GetTickCount();memcpy(predicted.origin,origin,12);active=true;}
        else if(authority && timestamp>0 && predicted.valid && predicted.count==expectedCount && predicted.index==currentIndex && GetTickCount()-predicted.time<250 && equal(origin,predicted.origin,.001f))active=true;
        else predicted.valid=false;
    }
    void projectile(BYTE* projectile,const float* origin,float* direction,int timestamp){
        if(!active)return;
        if(!projectile || !origin || !direction || *(DWORD*)(projectile+188)!=0 || (timestamp>0)!=authority){invalid=true;matched=false;return;}
        Event event={};event.authority=authority;event.enabled=enabled;event.index=currentIndex;event.pellet=currentCount;
        memcpy(event.original,direction,12);
        if(!authority){
            if(!invalid && currentCount<expectedCount && equal(origin,predicted.origin,.001f) && equal(direction,direction,0)){memcpy(predicted.direction[currentCount],direction,12);predicted.count=currentCount+1;}
            else invalid=true;
        }else{
            // Retail sends only its last predicted direction. Require that exact
            // first authority direction before accepting this in-process burst.
            if(!currentCount)matched=predicted.count>1 && equal(direction,predicted.direction[predicted.count-1],.00002f);
            if(currentCount>=predicted.count || !equal(origin,predicted.origin,.001f) || !equal(direction,direction,0)){invalid=true;matched=false;}
            if(!invalid && matched && currentCount<predicted.count){
                event.matched=true;
                if(enabled){memcpy(direction,predicted.direction[currentCount],12);event.applied=true;}
            }
        }
        ++currentCount;event.count=predicted.count;memcpy(event.direction,direction,12);if(observer)observer(event);
    }
    void finish(bool success){
        if(!active)return;
        if(!authority)predicted.valid=success && !invalid && predicted.count==expectedCount && currentCount==expectedCount;
        else predicted.valid=false;
        active=false;
    }
    bool install(BYTE* module){
        const BYTE fireBytes[]={0x55,0x8b,0xec,0x83,0xe4,0xf8},bulletBytes[]={0x8b,0x44,0x24,0x08,0x56,0x8b,0xf1};
        if(installed || !module || memcmp(module+0x978a0,fireBytes,sizeof(fireBytes)) || memcmp(module+0x612a0,bulletBytes,sizeof(bulletBytes)))return false;
        installed=this;core=module;originalFire=(Fire)detour(module+0x978a0,(void*)fire,fireBytes,sizeof(fireBytes));
        if(!originalFire){core=nullptr;installed=nullptr;return false;}
        originalBullet=(Bullet)detour(module+0x612a0,(void*)bullet,bulletBytes,sizeof(bulletBytes));
        if(!originalBullet){if(undo(module+0x978a0,(void*)originalFire,sizeof(fireBytes))){originalFire=nullptr;core=nullptr;installed=nullptr;}return false;}
        enabled=originalFire && originalBullet;return enabled;
    }
    void restore(){
        if(installed!=this)return;
        if(core && originalBullet){undo(core+0x612a0,(void*)originalBullet,7);originalBullet=nullptr;}
        if(core && originalFire){undo(core+0x978a0,(void*)originalFire,6);originalFire=nullptr;}
        predicted={};enabled=false;active=false;authority=false;matched=false;invalid=false;
        currentIndex=0;currentCount=0;expectedCount=0;core=nullptr;installed=nullptr;
    }
    ~Spread(){restore();}
};
inline Spread spread;
} }
