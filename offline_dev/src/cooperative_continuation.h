#pragma once
#include "cooperative_checkpoint.h"

namespace reborn {
struct CooperativeContinuation {
    DWORD magic=0x32435043,version=3,waveCount=0,spawned=0;
    float spawnDelay=0;
    DWORD spawnReady=0;
    DWORD encoded[8]={},counters[5]={};
    struct Player { DWORD slot=0,weaponMask=0,life=0;LONG ammo[6]={},reserve[6]={};float rotation[3]={}; } players[bots::kMaxMatchPlayers];
    struct Npc { DWORD pathIndex=0; } npcs[CooperativeCheckpoint::maxNpc];
    struct Wave { DWORD serial=0,number=0;float clock=0;DWORD type=0,parameterBytes=0,amount=0;BYTE flags[8]={}; };
    static constexpr DWORD maxWaves=1024;
    static constexpr DWORD nativeWaveBytes=44,maxWaveParameters=4096;
};
static_assert(sizeof(CooperativeContinuation::Wave)==32,"Pointer-free wave format");
inline bool validCooperativeContinuation(const CooperativeContinuation& value,const CooperativeCheckpoint& state){
    if(value.magic!=0x32435043 || value.version!=3 || value.waveCount>value.maxWaves || value.spawned>1000000 ||
       value.spawnReady>1 || !std::isfinite(value.spawnDelay) || std::fabs(value.spawnDelay)>600)return false;
    for(int seat=0;seat<bots::kMaxMatchPlayers;++seat){const auto& p=value.players[seat];
        if(p.slot>=6 || p.life>16 || (p.weaponMask&~63u))return false;
        for(float angle:p.rotation)if(!std::isfinite(angle) || std::fabs(angle)>1000000)return false;
        for(int slot=0;slot<6;++slot){
            if(p.ammo[slot]<-1 || p.ammo[slot]>10000000 || p.reserve[slot]<-1 || p.reserve[slot]>10000000)return false;
        }
        if(!((state.mask|state.botMask)&(1u<<seat)) && (p.slot || p.weaponMask))return false;
    }
    for(DWORD i=0;i<state.npcCount;++i)if(value.npcs[i].pathIndex>1000000)return false;
    return true;
}
inline bool validCooperativeWave(const CooperativeContinuation::Wave& wave){
    return std::isfinite(wave.clock) && wave.clock>=0 && wave.clock<86400 && wave.amount<=1000000 &&
        wave.parameterBytes<=CooperativeContinuation::maxWaveParameters;
}
}
