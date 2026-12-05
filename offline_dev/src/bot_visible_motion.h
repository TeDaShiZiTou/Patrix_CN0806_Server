#pragma once
#include <windows.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
namespace reborn {
// Retail 08061301: OnMove (RVA 0xC7EE0) fills CPlayerMovement, whose next
// tick (0x2E200) copies the received position directly into the visible unit.
// Reconcile small horizontal errors as velocity before that tick.
// Visible bots already follow authority collision/ground/jump decisions;
// their additional scene collision animator otherwise pushes the network
// pose back ~5 cm at walls and fights it again on the next packet. Suspend
// only this duplicate visual simulation. Human and authority physics, native
// mesh hitboxes, gravity/jump payloads and respawn teleports stay native.
class BotVisibleMotionFix {
    using OnMove = void (__thiscall*)(void*, void*, int, int);
    inline static BotVisibleMotionFix* active = nullptr;
    BYTE* core = nullptr;
    BYTE* visible = nullptr;
    DWORD mask = 0;
    bool remoteSnapshots = false;
    BYTE originalMove[5] = {};
    BYTE* trampoline = nullptr;
    BYTE* colliders[16] = {};
    void** originalTables[16] = {};
    void** clonedTables[16] = {};
    unsigned long reconciled = 0;
    static void __fastcall remoteCollision(void*, void*, void*, DWORD, float) {}
    static bool readPosition(BYTE* unit, float (&p)[3]) {
        BYTE* node = unit ? *(BYTE**)(unit + 4) : nullptr;
        if (!node || *(int*)(unit + 128) != 0) return false;
        float scratch[3] = {};
        float* value = ((float* (__thiscall*)(void*, void*))(*(void***)node)[116/4])(node, scratch);
        memcpy(p, value, 12);
        return isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]);
    }
    static void __fastcall onMove(BYTE* system, void*, BYTE* command, int a, int b) {
        BotVisibleMotionFix& fix=*active;
        const unsigned seat=command[16];
        BYTE* player=nullptr;
        float current[3]={};
        bool reconcile=seat<16 && (fix.mask&(1u<<seat)) && !command[19] &&
                       *(BYTE**)(system+0xE80)==fix.visible;
        if(reconcile){
            player=*(BYTE**)(fix.visible+28+seat*4);
            BYTE* unit=player?*(BYTE**)(player+172):nullptr;
            reconcile=readPosition(unit,current);
        }
        ((OnMove)fix.trampoline)(system,command,a,b);
        if(!reconcile)return;
        BYTE* movement=*(BYTE**)(player+0x34);
        if(!movement)return;
        // Native AI updates can exceed the nominal 47 ms packet horizon
        // under PvE load, and LAN snapshots are additionally coalesced.
        // Give both visible bot simulations the same bounded 150 ms horizon:
        // otherwise the host freezes while its guest continues predicting.
        // Authority collision, AI speed and human movement stay untouched.
        if(command[80] && *(float*)(movement+0xD0)<0.15f)
            *(float*)(movement+0xD0)=0.15f;
        const float* target=(float*)(command+20);
        const float dx=target[0]-current[0],dz=target[2]-current[2];
        if(!isfinite(dx)||!isfinite(dz)||dx*dx+dz*dz>3.5f*3.5f)return;
        // A final zero-velocity snapshot must also finish its small residual
        // correction instead of leaving a stopped bot behind its hitbox.
        if(dx*dx+dz*dz>0.000001f && *(float*)(movement+0xD0)<0.15f)
            *(float*)(movement+0xD0)=0.15f;
        float vx=*(float*)(command+44)*50.0f+dx*10.0f;
        float vz=*(float*)(command+52)*50.0f+dz*10.0f;
        const float speed=sqrtf(vx*vx+vz*vz);
        if(speed>4.0f){vx*=4.0f/speed;vz*=4.0f/speed;}
        *(float*)(movement+0xA0)=current[0];
        *(float*)(movement+0xA8)=current[2];
        *(float*)(movement+0xB8)=vx/50.0f;
        *(float*)(movement+0xC0)=vz/50.0f;
        ++fix.reconciled;
    }
    static bool write(BYTE* site,const void* data,size_t size){
        DWORD protection=0;if(!VirtualProtect(site,size,PAGE_EXECUTE_READWRITE,&protection))return false;
        memcpy(site,data,size);FlushInstructionCache(GetCurrentProcess(),site,size);
        VirtualProtect(site,size,protection,&protection);return true;
    }
public:
    void setRemoteSnapshots(bool remote,FILE* log=nullptr){
        if(remoteSnapshots==remote)return;
        remoteSnapshots=remote;
        if(log){fprintf(log,"Bot snapshot ownership remote=%d\n",remote?1:0);fflush(log);}
    }
    bool install(BYTE* module,BYTE* gm,DWORD botMask,FILE* log,bool remote=false){
        if(!botMask)return true;
        const BYTE expected[5]={0x83,0xEC,0x44,0x53,0x56};
        if(active || !module || !gm || memcmp(module+0xC7EE0,expected,5))return false;
        core=module;visible=gm;mask=botMask;remoteSnapshots=remote;
        for(int seat=0;seat<16;++seat)if(mask&(1u<<seat)){
            BYTE* player=*(BYTE**)(visible+28+seat*4);
            BYTE* unit=player?*(BYTE**)(player+172):nullptr;
            colliders[seat]=unit?*(BYTE**)(unit+8):nullptr;
            if(!colliders[seat])continue;
            originalTables[seat]=*(void***)colliders[seat];
            clonedTables[seat]=(void**)VirtualAlloc(nullptr,32*sizeof(void*),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
            if(!clonedTables[seat]){restore();return false;}
            memcpy(clonedTables[seat],originalTables[seat],32*sizeof(void*));
            clonedTables[seat][3]=(void*)remoteCollision;
            *(void***)colliders[seat]=clonedTables[seat];
        }
        memcpy(originalMove,module+0xC7EE0,5);
        trampoline=(BYTE*)VirtualAlloc(nullptr,10,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
        if(!trampoline){restore();return false;}
        memcpy(trampoline,originalMove,5);trampoline[5]=0xE9;
        *(DWORD*)(trampoline+6)=(DWORD)((module+0xC7EE5)-(trampoline+10));
        FlushInstructionCache(GetCurrentProcess(),trampoline,10);
        BYTE hook[5]={0xE9};*(DWORD*)(hook+1)=(DWORD)((BYTE*)onMove-(module+0xC7EE5));active=this;
        if(!write(module+0xC7EE0,hook,5)){active=nullptr;restore();return false;}
        if(log){fprintf(log,"Bot visible motion installed mask=0x%lX maxHorizontalMps=4.0 packetReconciliation=1 authorityPhysics=1\n",botMask);fflush(log);}
        if(log){fprintf(log,"Bot visible prediction maxSeconds=0.150 remote=%d nativeCoalescing=1\n",remoteSnapshots?1:0);fflush(log);}
        return true;
    }
    void restore(FILE* log=nullptr){
        if(active==this){
            if(!write(core+0xC7EE0,originalMove,5))return;
            active=nullptr;
        }
        if(trampoline)VirtualFree(trampoline,0,MEM_RELEASE);trampoline=nullptr;
        for(int seat=0;seat<16;++seat)if(clonedTables[seat]){
            if(colliders[seat])*(void***)colliders[seat]=originalTables[seat];
            VirtualFree(clonedTables[seat],0,MEM_RELEASE);
            clonedTables[seat]=nullptr;colliders[seat]=nullptr;originalTables[seat]=nullptr;
        }
        core=nullptr;visible=nullptr;mask=0;
        if(log){fprintf(log,"Bot visible motion summary reconciledPackets=%lu\n",reconciled);fflush(log);}
    }
    ~BotVisibleMotionFix(){restore();}
};
}
