#pragma once
#ifdef REBORN_GUNPLAY_QA
// Read-only observations of real gameplay sound requests and their actual
// DirectSound buffers. Nothing here creates or plays a test sound.
static const char* combatSoundContext="world";
static int combatSoundWeapon=-1,combatSoundLogic=-1;
struct CombatSoundRequest {
    DWORD sequence=0,at=0;
    int weapon=-1,logic=-1;
    const char* context="world";
};
static std::recursive_mutex combatSoundMutex;
static std::map<BYTE*,CombatSoundRequest> combatSoundPending;
static DWORD combatSoundSequence;
static DWORD combatHurtAt;
static bool combatHurtCaptured;
using CombatPlayerDamage=void (__thiscall*)(void*,void*,unsigned,void*,void*,int,int,int,int,int,int,int,int,int);
static CombatPlayerDamage combatOriginalPlayerDamage;
static void __fastcall combatPlayerDamage(BYTE* unit,void*,void* source,unsigned damage,void* hit,void* direction,int kind,int shooter,int target,int percent,int flag1,int flag2,int element,int power,int flag3) {
    BYTE* manager=*(BYTE**)(unit+124);
    const int side=manager[601]?1:0;
    const int before=~**(int**)(unit+132),armourBefore=~**(int**)(unit+136);
    const DWORD entered=GetTickCount()-gunplayStart;
    const char* previous=combatSoundContext;const int previousLogic=combatSoundLogic;
    combatSoundContext="player-hit";combatSoundLogic=side;
    combatOriginalPlayerDamage(unit,source,damage,hit,direction,kind,shooter,target,percent,flag1,flag2,element,power,flag3);
    combatSoundContext=previous;combatSoundLogic=previousLogic;
    const int after=~**(int**)(unit+132),armourAfter=~**(int**)(unit+136);
    fprintf(logfile,"COMBATQA player_damage ms=%lu done=%lu side=%d shooter=%d target=%d damage=%u percent=%d element=%d before=%d after=%d armourBefore=%d armourAfter=%d\n",
        entered,GetTickCount()-gunplayStart,side,shooter,target,damage,percent,element,before,after,armourBefore,armourAfter);
    if(side==0 && target==(int)*(DWORD*)(battleSystem+0xf14) &&
       (after<before || armourAfter<armourBefore) && !combatHurtAt)combatHurtAt=GetTickCount();
    fflush(logfile);
}
static void (__thiscall* combatOriginalDirection)(BYTE*,int);
static void __fastcall combatPlayerDirection(BYTE* window,void*,int direction) {
    combatOriginalDirection(window,direction);
    combatHurtAt=GetTickCount();
    fprintf(logfile,"COMBATQA player_direction ms=%lu direction=%d nativeWindow=%d timers=%.3f,%.3f,%.3f,%.3f,%.3f\n",
        GetTickCount()-gunplayStart,direction,*(void***)window==(void**)(battleCore+0x13dfac),
        *(float*)(window+0xbc),*(float*)(window+0xc0),*(float*)(window+0xc4),*(float*)(window+0xc8),*(float*)(window+0xcc));
    fflush(logfile);
}
static void (__thiscall* combatOriginalHurt)(BYTE*);
static void __fastcall combatPlayerHurt(BYTE* window,void*) {
    combatOriginalHurt(window);
    combatHurtAt=GetTickCount();
    fprintf(logfile,"COMBATQA player_blood ms=%lu nativeScreenEffect=1 window=%lu\n",
        GetTickCount()-gunplayStart,(DWORD)window);fflush(logfile);
}
static char (__thiscall* combatOriginalTowerDamage)(BYTE*,float);
static char __fastcall combatTowerDamage(BYTE* tower,void*,float damage) {
    int before=*(int*)(tower+0x208),degraded=*(int*)(tower+0x234);
    const char* previous=combatSoundContext;combatSoundContext="tower-damage";
    char result=combatOriginalTowerDamage(tower,damage);combatSoundContext=previous;
    fprintf(logfile,"COMBATQA tower_damage ms=%lu damage=%.3f before=%d after=%d maximum=%d degradedBefore=%d degradedAfter=%d destroyed=%d\n",
        GetTickCount()-gunplayStart,damage,before,*(int*)(tower+0x208),*(int*)(tower+0x20C),
        degraded,*(int*)(tower+0x234),tower[0x214]);fflush(logfile);return result;
}
static DWORD combatPcmHash(const BYTE* bytes,DWORD count) {
    DWORD hash=2166136261u;
    for(DWORD i=0;i<count;++i)hash=(hash^bytes[i])*16777619u;
    return hash;
}
static bool combatSoundPlaying(BYTE* sound,const CombatSoundRequest& request) {
    BYTE* buffer=*(BYTE**)(sound+56);
    if(!buffer)return false;
    auto table=*(void***)buffer;DWORD status=0;
    HRESULT statusResult=((HRESULT (WINAPI*)(void*,DWORD*))table[9])(buffer,&status);
    if(FAILED(statusResult) || !(status&1))return false;
    BYTE* source=*(BYTE**)(sound+68);
    if(!source)source=sound;
    BYTE* pcm=*(BYTE**)(source+28);DWORD bytes=*(DWORD*)(source+32);
    DWORD firstSize=0,secondSize=0;void* first=nullptr;void* second=nullptr;
    HRESULT locked=pcm && bytes && bytes<=4*1024*1024 ?
        ((HRESULT (WINAPI*)(void*,DWORD,DWORD,void**,DWORD*,void**,DWORD*,DWORD))table[11])
        (buffer,0,bytes,&first,&firstSize,&second,&secondSize,0):E_FAIL;
    bool identical=SUCCEEDED(locked) && firstSize+secondSize==bytes;
    DWORD hash=pcm && bytes<=4*1024*1024?combatPcmHash(pcm,bytes):0;
    if(SUCCEEDED(locked)){
        identical=identical && !memcmp(first,pcm,firstSize) &&
            (!secondSize || !memcmp(second,pcm+firstSize,secondSize));
        ((HRESULT (WINAPI*)(void*,void*,DWORD,void*,DWORD))table[19])
            (buffer,first,firstSize,second,secondSize);
    }
    LONG volume=-10000;
    HRESULT volumeResult=((HRESULT (WINAPI*)(void*,LONG*))table[6])(buffer,&volume);
    fprintf(logfile,"COMBATQA audio_playing ms=%lu request=%lu context=%s weapon=%d logicOnly=%d delay=%lu status=%lu pcmBytes=%lu pcmHash=%08lX pcmMatches=%d volume=%ld volumeHR=%08lX channels=%u rate=%lu bits=%u state=%lu\n",
        GetTickCount()-gunplayStart,request.sequence,request.context,request.weapon,request.logic,
        GetTickCount()-request.at,status,bytes,hash,identical,volume,(DWORD)volumeResult,
        *(WORD*)(source+38),*(DWORD*)(source+40),*(WORD*)(source+50),*(DWORD*)(sound+24));
    fflush(logfile);return true;
}
static void combatSoundRequest(BYTE* sound,bool accepted) {
    std::lock_guard<std::recursive_mutex> lock(combatSoundMutex);
    if(combatSoundSequence>=768)return;
    CombatSoundRequest request={++combatSoundSequence,GetTickCount(),combatSoundWeapon,combatSoundLogic,combatSoundContext};
    fprintf(logfile,"COMBATQA audio_request ms=%lu request=%lu context=%s weapon=%d logicOnly=%d accepted=%d sound=%lu\n",
        GetTickCount()-gunplayStart,request.sequence,request.context,request.weapon,request.logic,accepted,(DWORD)sound);
    if(accepted && !combatSoundPlaying(sound,request))combatSoundPending[sound]=request;
}
static void combatSoundDestroy(BYTE* sound) {
    std::lock_guard<std::recursive_mutex> lock(combatSoundMutex);combatSoundPending.erase(sound);
}
static void combatSoundPoll() {
    std::lock_guard<std::recursive_mutex> lock(combatSoundMutex);
    for(auto at=combatSoundPending.begin();at!=combatSoundPending.end();){
        if(combatSoundPlaying(at->first,at->second))at=combatSoundPending.erase(at);
        else ++at;
    }
}
static void combatSoundObserve() {
    if(!GetEnvironmentVariableA("REBORN_QA_COMBAT_FEEDBACK",nullptr,0))return;
    reborn::SoundLoadingFix::qaPlaybackObserver=combatSoundRequest;
    reborn::SoundLoadingFix::qaDestroyObserver=combatSoundDestroy;
    fprintf(logfile,"COMBATQA actual gameplay audio observer enabled syntheticSounds=0\n");
}
#endif
