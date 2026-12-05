#pragma once
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <map>
#include <mutex>

namespace reborn {
// ell_md.dll retail 08061301, audited with IDA and native stack sampling:
// CD3DSound3D's clone (140C00) creates/upload a DirectSound voice for every
// sound node, including silent character/weapon templates. On current Windows
// this repeatedly rebuilds the audio graph. Retain native decoded resources
// and per-instance parameters during loading; create the independent native
// voice on its first play. Stereo music and sounds already playing stay native.
class SoundLoadingFix {
    using Clone=char (__thiscall*)(BYTE*,BYTE*,void*,BYTE*);
    using Destroy=void* (__thiscall*)(BYTE*,unsigned);
    using SetFloat=void (__thiscall*)(BYTE*,float);
    using SetFrequency=int (__thiscall*)(BYTE*,int);
    using Play=char (__thiscall*)(BYTE*,float);
    using Reverb=int (__thiscall*)(BYTE*,char);
    using ReverbParams=int (__thiscall*)(BYTE*,float,float,float,float);
    struct Pending {
        void* device=nullptr;
        bool frequencySet=false,reverb=false,hasReverbParams=false,outerVolumeSet=false;
        float reverbParams[4]={};
    };
    inline static SoundLoadingFix* active=nullptr;
    BYTE* engine=nullptr;
    BYTE originalClone[8]={};
    BYTE* trampoline=nullptr;
    Clone clone=nullptr;
    void** vtable=nullptr;
    static constexpr int kSlots[]={0,2,3,13,40,41,42,30,25};
    void* originalSlots[9]={};
    std::map<BYTE*,Pending> pending;
    mutable std::recursive_mutex mutex;
    bool loading=true;
    unsigned long deferred=0,materialized=0,failed=0,discarded=0,playAccepted=0;
    static bool isCommittedReadable(const void* address,size_t size) {
        if(!address || !size)return false;
        MEMORY_BASIC_INFORMATION mbi={};
        if(!VirtualQuery(address,&mbi,sizeof(mbi)))return false;
        if(mbi.State!=MEM_COMMIT)return false;
        const DWORD protect=mbi.Protect;
        if(protect&(PAGE_NOACCESS|PAGE_GUARD))return false;
        const DWORD readable=PAGE_READONLY|PAGE_READWRITE|PAGE_WRITECOPY|
            PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY;
        if((protect&readable)==0)return false;
        const BYTE* base=(const BYTE*)mbi.BaseAddress;
        const BYTE* ptr=(const BYTE*)address;
        return ptr>=base && (size_t)((base+mbi.RegionSize)-ptr)>=size;
    }
    static bool patch(void* target,const void* bytes,size_t size) {
        if(!isCommittedReadable(target,size))return false;
        DWORD protection=0;
        if(!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&protection))return false;
        memcpy(target,bytes,size);VirtualProtect(target,size,protection,&protection);
        FlushInstructionCache(GetCurrentProcess(),target,size);return true;
    }
    static void retainManager(BYTE* manager) {
        DWORD offset=*(DWORD*)(*(BYTE**)(manager+4)+4);
        ++*(DWORD*)(manager+offset+8);
    }
    static void releaseSound(BYTE* sound) {
        if((*(DWORD*)(sound+4))--==1)
            ((Destroy)(*(void***)sound)[0])(sound,1);
    }
    bool realize(BYTE* sound) {
        auto found=pending.find(sound);if(found==pending.end())return true;
        Pending state=found->second;pending.erase(found);
        BYTE* source=*(BYTE**)(sound+68);
        BYTE* owner=*(BYTE**)(sound+12);
        // Transfer the held source reference to the original clone. Its owner
        // assignment releases/reacquires our native virtual-base reference.
        *(BYTE**)(sound+68)=nullptr;
        const bool ok=clone(sound,owner,state.device,source)!=0;
        releaseSound(source);
        if(!ok){++failed;return false;}
        ++materialized;
        // The native bulk setter stores outside-cone volume in dB, whereas
        // the individual setter caches linear gain. Preserve that distinction
        // and commit the exact final native 3D state before playback.
        DWORD parameters[15];memcpy(parameters,sound+124,sizeof(parameters));
        const float outside=*(float*)(sound+168);
        if(state.outerVolumeSet)
            ((float*)parameters)[11]=(float)(outside==0.0f?-10000:(int)(log10(outside)*1000.0));
        // Retail inverts its Boolean before DS3D_*: 1 commits immediately.
        ((int (__thiscall*)(BYTE*,const void*,char))originalSlots[7])(sound,parameters,1);
        *(float*)(sound+168)=outside;
        ((SetFloat)originalSlots[1])(sound,*(float*)(sound+96));
        ((SetFloat)originalSlots[6])(sound,*(float*)(sound+100));
        if(state.frequencySet)((SetFrequency)originalSlots[2])(sound,*(int*)(sound+104));
        ((Reverb)originalSlots[4])(sound,(char)state.reverb);
        if(state.reverb && state.hasReverbParams)
            ((ReverbParams)originalSlots[5])(sound,state.reverbParams[0],state.reverbParams[1],state.reverbParams[2],state.reverbParams[3]);
        return true;
    }
    static char __fastcall cloneSound(BYTE* sound,void*,BYTE* owner,void* device,BYTE* source) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);
        // Only untouched native clone instances with an already decoded source
        // are eligible. All other construction keeps the native path.
        if(!fix.loading || !source || !owner || !device ||
           *(void***)sound!=fix.vtable || !*(void**)(source+28) || !*(DWORD*)(source+32) ||
           *(void**)(sound+12) || *(void**)(sound+28) || *(void**)(sound+56) || *(void**)(sound+68))
            return fix.clone(sound,owner,device,source);
        Pending state;state.device=device;
        if(!fix.pending.emplace(sound,state).second)return fix.clone(sound,owner,device,source);
        *(DWORD*)(sound+32)=*(DWORD*)(source+32);
        memcpy(sound+36,source+36,18);
        *(DWORD*)(sound+92)=*(DWORD*)(source+92);
        *(BYTE**)(sound+68)=source;++*(DWORD*)(source+4);
        *(BYTE**)(sound+12)=owner;retainManager(owner);
        ++fix.deferred;return 1;
    }
    static void* __fastcall destroySound(BYTE* sound,void*,unsigned flags) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);
#ifdef REBORN_GUNPLAY_QA
        if(qaDestroyObserver)qaDestroyObserver(sound);
#endif
        if(fix.pending.erase(sound))++fix.discarded;
        // Native destruction balances both source and owner references.
        return ((Destroy)fix.originalSlots[0])(sound,flags);
    }
    static void __fastcall setVolume(BYTE* sound,void*,float value) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);
        if(fix.pending.count(sound))*(float*)(sound+96)=value;
        else ((SetFloat)fix.originalSlots[1])(sound,value);
    }
    static int __fastcall setFrequency(BYTE* sound,void*,int value) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);auto found=fix.pending.find(sound);
        if(found==fix.pending.end())return ((SetFrequency)fix.originalSlots[2])(sound,value);
        found->second.frequencySet=true;*(int*)(sound+104)=value;return 0;
    }
    static char __fastcall playSound(BYTE* sound,void*,float volume) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);if(!fix.realize(sound))return 0;
        char result=((Play)fix.originalSlots[3])(sound,volume);
#ifdef REBORN_GUNPLAY_QA
        if(qaPlaybackObserver)qaPlaybackObserver(sound,result!=0);
#endif
        if(result)++fix.playAccepted;return result;
    }
    static int __fastcall setReverb(BYTE* sound,void*,char enabled) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);auto found=fix.pending.find(sound);
        if(found==fix.pending.end())return ((Reverb)fix.originalSlots[4])(sound,enabled);
        found->second.reverb=enabled!=0;return 0;
    }
    static int __fastcall setReverbParams(BYTE* sound,void*,float a,float b,float c,float d) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);auto found=fix.pending.find(sound);
        if(found==fix.pending.end())return ((ReverbParams)fix.originalSlots[5])(sound,a,b,c,d);
        found->second.hasReverbParams=true;
        float params[]={a,b,c,d};memcpy(found->second.reverbParams,params,sizeof(params));
        *(float*)(sound+356)=a==0.0f?-96.0f:10.0f*log10f(a);
        *(float*)(sound+360)=b==0.0f?-96.0f:10.0f*log10f(b);
        *(float*)(sound+364)=c*2999.9990234375f+0.001000000047497451f;
        *(float*)(sound+368)=d*0.9980000257492065f+0.001000000047497451f;return 0;
    }
    static void __fastcall setMixVolume(BYTE* sound,void*,float value) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);
        if(fix.pending.count(sound))*(float*)(sound+100)=value;
        else ((SetFloat)fix.originalSlots[6])(sound,value);
    }
    static int __fastcall setAll3d(BYTE* sound,void*,const void* values,char deferredCommit) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);auto found=fix.pending.find(sound);
        if(found!=fix.pending.end()){memcpy(sound+124,values,60);found->second.outerVolumeSet=false;return 0;}
        return ((int (__thiscall*)(BYTE*,const void*,char))fix.originalSlots[7])(sound,values,deferredCommit);
    }
    static int __fastcall setOutsideVolume(BYTE* sound,void*,float gain,char deferredCommit) {
        auto& fix=*active;std::lock_guard<std::recursive_mutex> lock(fix.mutex);auto found=fix.pending.find(sound);
        if(found!=fix.pending.end())found->second.outerVolumeSet=true;
        return ((int (__thiscall*)(BYTE*,float,char))fix.originalSlots[8])(sound,gain,deferredCommit);
    }
public:
#ifdef REBORN_GUNPLAY_QA
    inline static void (*qaPlaybackObserver)(BYTE*,bool)=nullptr;
    inline static void (*qaDestroyObserver)(BYTE*)=nullptr;
#endif
#ifdef REBORN_MOVEMENT_QA
    bool verifyNativeQa(FILE* log);
#endif
    bool install(BYTE* module,FILE* log) {
        if(!module || active)return false;
        const DWORD functions[]={0x141260,0x140650,0x1406c0,0x140300,0x140810,0x140b00,0x140740,0x141150,0x140a10};
        const BYTE prefix[]={0x83,0xec,0x28,0xa1};
        auto table=(void**)(module+0x21fffc);
        if(memcmp(module+0x140c00,prefix,sizeof(prefix)) || *(DWORD*)(module+0x140c04)!=(DWORD)(module+0x26da5c))return false;
        for(size_t i=0;i<_countof(kSlots);++i)if(table[kSlots[i]]!=module+functions[i])return false;
        engine=module;vtable=table;memcpy(originalClone,module+0x140c00,8);
        trampoline=(BYTE*)VirtualAlloc(nullptr,13,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
        if(!trampoline){engine=nullptr;return false;}
        memcpy(trampoline,originalClone,8);trampoline[8]=0xe9;
        *(DWORD*)(trampoline+9)=(DWORD)((module+0x140c08)-(trampoline+13));
        FlushInstructionCache(GetCurrentProcess(),trampoline,13);
        clone=(Clone)trampoline;active=this;
        BYTE jump[8]={0xe9,0,0,0,0,0x90,0x90,0x90};
        *(DWORD*)(jump+1)=(DWORD)((BYTE*)cloneSound-(module+0x140c05));
        for(size_t i=0;i<_countof(kSlots);++i)originalSlots[i]=vtable[kSlots[i]];
        void* hooks[]={(void*)destroySound,(void*)setVolume,(void*)setFrequency,(void*)playSound,
            (void*)setReverb,(void*)setReverbParams,(void*)setMixVolume,(void*)setAll3d,(void*)setOutsideVolume};
        if(!patch(module+0x140c00,jump,sizeof(jump))){restore();return false;}
        for(size_t i=0;i<_countof(kSlots);++i)
            if(!patch(vtable+kSlots[i],hooks+i,sizeof(void*))){restore();return false;}
#ifdef REBORN_MOVEMENT_QA
        char control[2]={};if(GetEnvironmentVariableA("REBORN_QA_AUDIO_EAGER_CONTROL",control,sizeof(control)))loading=false;
#endif
        if(log){fprintf(log,"Sound loading optimization installed lazyNativeVoices=%d stereoMusicUnchanged=1\n",loading?1:0);fflush(log);}
        return true;
    }
    void finishLoading() {std::lock_guard<std::recursive_mutex> lock(mutex);loading=false;}
    void logSummary(FILE* log) const {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if(engine && log){fprintf(log,"Sound loading summary deferred=%lu materialized=%lu discarded=%lu pending=%zu failed=%lu playAccepted=%lu\n",
            deferred,materialized,discarded,pending.size(),failed,playAccepted);fflush(log);}
    }
    void restore() {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if(engine){
            patch(engine+0x140c00,originalClone,sizeof(originalClone));
            for(size_t i=0;i<_countof(kSlots);++i)if(originalSlots[i]){
                patch(vtable+kSlots[i],&originalSlots[i],sizeof(void*));
                originalSlots[i]=nullptr;
            }
        }
        if(trampoline)VirtualFree(trampoline,0,MEM_RELEASE);
        trampoline=nullptr;engine=nullptr;clone=nullptr;vtable=nullptr;
        if(active==this)active=nullptr;
    }
    ~SoundLoadingFix(){restore();}
};
}
