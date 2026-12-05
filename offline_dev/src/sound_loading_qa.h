#pragma once
#ifdef REBORN_MOVEMENT_QA
namespace reborn {
// Native audio fixtures only: query the actual DirectSound buffers, PCM data,
// playback and independent 3D settings. No player or match-state writes.
inline bool SoundLoadingFix::verifyNativeQa(FILE* log) {
    unsigned checks=0,errors=0;
    auto check=[&](const char* name,bool ok) {
        ++checks;if(!ok)++errors;fprintf(log,"SOUND_LOADING_QA name=%s passed=%d\n",name,ok?1:0);fflush(log);
    };
    if(pending.empty()){check("decoded_source_available",false);return false;}
    const auto seed=*pending.begin();
    BYTE* source=*(BYTE**)(seed.first+68);BYTE* owner=*(BYTE**)(seed.first+12);
    const DWORD sourceRefs=*(DWORD*)(source+4);
    DWORD* ownerRefs=(DWORD*)(owner+*(DWORD*)(*(BYTE**)(owner+4)+4)+8);
    const DWORD heldOwnerRefs=*ownerRefs;
    const size_t heldPending=pending.size();
    const bool wasLoading=loading;loading=true;
    BYTE* sounds[2]={};
    auto make=[&]()->BYTE* {
        BYTE* memory=((BYTE* (__cdecl*)(size_t))(engine+0x159c3c))(0x174);
        if(!memory)return nullptr;
        ((void (__thiscall*)(BYTE*))(engine+0x140fe0))(memory);
        if(!cloneSound(memory,nullptr,owner,seed.second.device,source)){
            ((Destroy)vtable[0])(memory,1);return nullptr;
        }
        return memory;
    };
    BYTE* canceled=make();
    check("canceled_clone_has_no_hardware_voice",canceled && pending.count(canceled) && !*(void**)(canceled+56));
    const auto beforeMaterialized=materialized;
    if(canceled)((Destroy)vtable[0])(canceled,1);
    check("canceled_clone_releases_without_realizing",materialized==beforeMaterialized && pending.size()==heldPending);
    for(int side=0;side<2;++side) {
        BYTE* sound=sounds[side]=make();
        check("clone_deferred",sound && pending.count(sound) && !*(void**)(sound+56));
        if(!sound)continue;
        float state[15]={3.25f+side,4.5f,-7.0f,0.25f,0.5f,-0.75f,0.2f,0.8f,0,0,1,side?-2400.0f:-1400.0f,1.5f,80.0f,0};
        ((int (__thiscall*)(BYTE*,const void*,char))vtable[30])(sound,state,0);
        if(!side)((int (__thiscall*)(BYTE*,float,char))vtable[25])(sound,0.5f,0);
        ((SetFloat)vtable[2])(sound,0.75f);((SetFloat)vtable[42])(sound,0.6f);
        const int frequency=*(DWORD*)(source+40)/(side?1:2);
        ((SetFrequency)vtable[3])(sound,frequency);
        if(!side){
            ((Reverb)vtable[40])(sound,1);
            ((ReverbParams)vtable[41])(sound,0.5f,0.25f,0.4f,0.2f);
        }
        check("setters_keep_voice_deferred",!*(void**)(sound+56));
        check("native_play_accepted",((Play)vtable[13])(sound,1.0f)!=0);
        BYTE* buffer=*(BYTE**)(sound+56);BYTE* spatial=*(BYTE**)(sound+60);
        check("independent_native_interfaces_created",buffer && spatial && *(void**)(sound+64) && !pending.count(sound));
        if(!buffer || !spatial)continue;
        DWORD pcmSize=*(DWORD*)(source+32),part1=0,part2=0;void* data1=nullptr;void* data2=nullptr;
        auto bt=*(void***)buffer;
        HRESULT lock=((HRESULT (WINAPI*)(void*,DWORD,DWORD,void**,DWORD*,void**,DWORD*,DWORD))bt[11])(buffer,0,pcmSize,&data1,&part1,&data2,&part2,0);
        bool pcm=SUCCEEDED(lock) && part1+part2==pcmSize;
        if(SUCCEEDED(lock)){
            BYTE* expected=*(BYTE**)(source+28);
            pcm=pcm && !memcmp(data1,expected,part1) && (!part2 || !memcmp(data2,expected+part1,part2));
            ((HRESULT (WINAPI*)(void*,void*,DWORD,void*,DWORD))bt[19])(buffer,data1,part1,data2,part2);
        }
        check("directsound_pcm_matches_original_resource",pcm);
        DWORD parameters[16]={64};
        HRESULT got=((HRESULT (WINAPI*)(void*,void*))(*(void***)spatial)[3])(spatial,parameters);
        auto close=[](float a,float b){return fabsf(a-b)<0.0001f;};
        auto f=(float*)parameters;
        fprintf(log,"SOUND_LOADING_QA parameters side=%d hr=%08lX pos=%.3f,%.3f,%.3f vel=%.3f,%.3f,%.3f angles=%lu,%lu dir=%.3f,%.3f,%.3f outside=%ld min=%.3f max=%.3f mode=%lu\n",
            side,(unsigned long)got,f[1],f[2],f[3],f[4],f[5],f[6],parameters[7],parameters[8],f[9],f[10],f[11],(long)parameters[12],f[13],f[14],parameters[15]);
        check("independent_3d_position_velocity_orientation",SUCCEEDED(got) && close(f[1],state[0]) && close(f[2],state[1]) && close(f[3],state[2]) &&
            close(f[4],state[3]) && close(f[5],state[4]) && close(f[6],state[5]) && close(f[9],0) && close(f[10],0) && close(f[11],1));
        check("cone_angles_volume_distances_and_mode",parameters[7]==72 && parameters[8]==288 &&
            (int)parameters[12]==(side?-2400:-301) && close(f[13],1.5f) && close(f[14],80.0f) && parameters[15]==*(DWORD*)(engine+0x26c934));
        DWORD actualFrequency=0;LONG volume=0;
        HRESULT frequencyResult=((HRESULT (WINAPI*)(void*,DWORD*))bt[8])(buffer,&actualFrequency);
        ((HRESULT (WINAPI*)(void*,LONG*))bt[6])(buffer,&volume);
        fprintf(log,"SOUND_LOADING_QA pitch_volume side=%d freq=%lu expectedFreq=%d volume=%ld cachedGain=%.6f mix=%.6f\n",side,actualFrequency,frequency,volume,*(float*)(sound+96),*(float*)(sound+100));
        DWORD caps[5]={20};HRESULT capsResult=((HRESULT (WINAPI*)(void*,void*))bt[3])(buffer,caps);
        const bool pitch=SUCCEEDED(frequencyResult)?actualFrequency==(DWORD)frequency:
            (SUCCEEDED(capsResult) && !(caps[1]&0x20) && *(int*)(sound+104)==frequency);
        check("native_pitch_capability_and_volume_preserved",pitch &&
            abs(volume-(int)(log10(*(float*)(sound+96)* *(float*)(sound+100))*1000.0))<=1);
        if(!side){
            BYTE* effect=nullptr;BYTE* buffer8=*(BYTE**)(sound+64);
            HRESULT fx=((HRESULT (WINAPI*)(void*,const void*,DWORD,const void*,void**))(*(void***)buffer8)[23])(buffer8,engine+0x23325c,0,engine+0x23327c,(void**)&effect);
            float actual[4]={};
            if(SUCCEEDED(fx) && effect){
                fx=((HRESULT (WINAPI*)(void*,void*))(*(void***)effect)[4])(effect,actual);
                ((ULONG (WINAPI*)(void*))(*(void***)effect)[2])(effect);
            }else fx=E_FAIL;
            bool parametersMatch=SUCCEEDED(fx);
            for(int i=0;i<4;++i)parametersMatch=parametersMatch && close(actual[i],*(float*)(sound+356+i*4));
            check("native_reverb_effect_and_parameters_preserved",parametersMatch);
        }
        ((bool (__thiscall*)(BYTE*,float))vtable[1])(sound,0.001f);
        DWORD status=0;HRESULT statusResult=((HRESULT (WINAPI*)(void*,DWORD*))bt[9])(buffer,&status);
        check("directsound_actually_playing",SUCCEEDED(statusResult) && (status&1)!=0 && *(DWORD*)(sound+24)==2);
        ((char (__thiscall*)(BYTE*))vtable[16])(sound);
    }
    check("two_actors_have_distinct_voices",sounds[0] && sounds[1] && *(void**)(sounds[0]+56)!=*(void**)(sounds[1]+56) &&
        *(void**)(sounds[0]+60)!=*(void**)(sounds[1]+60));
    for(BYTE* sound:sounds)if(sound){
        // Native removeSound both removes the queue entry and releases the
        // caller's sound reference. It performs destruction when appropriate.
        ((void (__thiscall*)(BYTE*,BYTE*))(*(void***)owner)[10])(owner,sound);
    }
    loading=wasLoading;
    check("native_source_and_manager_references_balanced",*(DWORD*)(source+4)==sourceRefs && *ownerRefs==heldOwnerRefs && pending.size()==heldPending);
    fprintf(log,"SOUND_LOADING_QA summary checks=%u failed=%u\n",checks,errors);fflush(log);
    return errors==0;
}
}
#endif
