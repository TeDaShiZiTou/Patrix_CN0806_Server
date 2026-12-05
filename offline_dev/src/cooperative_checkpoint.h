#pragma once
#include "cooperative_pve.h"

namespace reborn {
// Fixed-width battle observations. Process addresses and native object images
// must never cross a process boundary.
struct CooperativeCheckpoint {
    static constexpr DWORD maxNpc=256,maxObjectives=32;
    DWORD magic=0x31504350,version=2,scene=0,mask=0,botMask=0;
    DWORD npcCount=0,objectiveCount=0,difficulty=0;
    char session[96]={};
    ULONGLONG npcHealthSequence=0;
    float commandClock=0,waveClock=0;
    struct Player { DWORD id=0;float position[3]={};LONG hp=0,armor=0,level=0,xp=0,kills=0,deaths=0;double damage=0; } players[bots::kMaxMatchPlayers];
    struct Npc { DWORD id=0,actionState=0;float position[3]={};LONG hp=0; } npcs[maxNpc];
    struct Objective { LONG hp=0,maximum=0; } objectives[maxObjectives];
};
static_assert(sizeof(CooperativeCheckpoint)==7312 && sizeof(CooperativeCheckpoint)<lan::battleCheckpointMax,"Cooperative checkpoint layout v2");

inline bool validCooperativeCheckpoint(const CooperativeCheckpoint& value,const Profile& profile){
    auto clock=[](float v){return std::isfinite(v) && v>=0 && v<86400;};
    auto position=[](const float (&v)[3]){for(float x:v)if(!std::isfinite(x) || std::fabs(x)>1000000)return false;return true;};
    auto count=[](LONG n){return n>=0 && n<=10000000;};
    lan::BattleOpen match={};
    if(!lan::battleOpen(profile.pvpSession,profile.pvpSeat,profile.pvpMask,match) || memcmp(value.session,match.session,sizeof(value.session)))return false;
    const auto roster=pveMatchRoster(profile);
    if(value.magic!=0x31504350 || value.version!=2 || profile.mode!=6 || value.difficulty!=DWORD(profile.difficulty) ||
       value.scene>1 || value.scene!=DWORD(profile.scene) || value.mask!=profile.pvpMask ||
       value.botMask!=roster.botMask || (value.mask&value.botMask) ||
       value.mask<=1 || !(value.mask&1) || (value.mask&~pvpSeatMask) ||
       value.npcCount>value.maxNpc || value.objectiveCount>value.maxObjectives ||
       !clock(value.commandClock) || !clock(value.waveClock))return false;
    for(int i=0;i<bots::kMaxMatchPlayers;++i){const auto& p=value.players[i];
        if(!((value.mask|value.botMask)&(1u<<i))){
            if(p.id || p.position[0] || p.position[1] || p.position[2] || p.hp || p.armor || p.level || p.xp || p.kills || p.deaths || p.damage)return false;
            continue;
        }
        if(!p.id || p.id!=pveRosterRoleId(profile,roster,i) || !position(p.position) || !count(p.hp) || !count(p.armor) ||
           p.level<1 || p.level>14 || !count(p.xp) || !count(p.kills) || !count(p.deaths) ||
           !std::isfinite(p.damage) || p.damage<0 || p.damage>2147483647.0)return false;
        for(int j=0;j<i;++j)if(value.players[j].id==p.id)return false;
    }
    for(DWORD i=0;i<value.npcCount;++i){const auto& npc=value.npcs[i];
        if(npc.id>65535 || npc.actionState>65535 || !position(npc.position) || !count(npc.hp))return false;
        for(DWORD j=0;j<i;++j)if(value.npcs[j].id==npc.id)return false;
    }
    for(DWORD i=0;i<value.objectiveCount;++i){const auto& o=value.objectives[i];
        if(!count(o.maximum) || !count(o.hp) || o.hp>o.maximum)return false;
    }
    return true;
}

inline bool readCooperativeCheckpoint(const void* data,size_t size,const Profile& profile,CooperativeCheckpoint& result){
    if(!data || size!=sizeof(result))return false;
    CooperativeCheckpoint value;memcpy(&value,data,size);
    if(!validCooperativeCheckpoint(value,profile))return false;
    result=value;return true;
}
}
