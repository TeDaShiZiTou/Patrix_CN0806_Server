#pragma once
#include "local_pvp.h"
#include "offline_frontend.h"
#include "pve_rewards.h"
#include "native_battle_stats.h"
#include "pvp_bots.h"
#include <cmath>

namespace reborn {
inline bots::MatchRosterPlan pveMatchRoster(const Profile& profile){
    return bots::buildRosterPlan(6,profile.pvpSession.empty()?1u:profile.pvpMask,profile.botTargetPlayers);
}
inline DWORD pveRosterRoleId(const Profile& profile,const bots::MatchRosterPlan& roster,int seat){
    if(seat<0 || seat>=bots::kMaxMatchPlayers)return 0;
    if(roster.botMask&(1u<<seat))return roster.roleId[seat];
    if(seat<0 || seat>=maxPvpPlayers || !(roster.humanMask&(1u<<seat)))return 0;
    return profile.pvpSession.empty()?(profile.settlementOwner?profile.settlementOwner:1u):profile.pvpIds[seat];
}
// Retail NPC commands synchronize spawning, motion and death, but carry no
// current HP. Publish the host's calculated HP separately; never replay damage
// calculation on clients (that would also award XP and report another hit).
struct CooperativeNpcHealth {
    DWORD magic=0x484e5650,version=1,id=0;
    LONG health=0;
    ULONGLONG sequence=0;
};
static_assert(sizeof(CooperativeNpcHealth)==24,"Cooperative NPC state wire layout");
inline bool readCooperativeNpcHealth(const void* data,size_t bytes,int mode,int seat,
                                     ULONGLONG previous,CooperativeNpcHealth& result) {
    if(!data || bytes!=sizeof(result) || mode!=6 || seat<=0 || seat>=maxPvpPlayers)return false;
    CooperativeNpcHealth value;memcpy(&value,data,sizeof(value));
    if(value.magic!=0x484e5650 || value.version!=1 || value.id>65535 ||
       value.health<0 || value.health>10000000 || value.sequence<=previous)return false;
    result=value;return true;
}
// The retail PVE panel uses kills, deaths, level and encoded double damage.
// Deliver the host's final counters as one roster-matched batch before rewards.
struct CooperativePveStatistics {
    DWORD magic=0x53505650,version=2,mask=0,reserved=0;
    struct Player { DWORD id=0;LONG counters[3]={};double damage=0; } players[bots::kMaxMatchPlayers];
};
static_assert(sizeof(CooperativePveStatistics)==400,"Cooperative PVE statistics wire layout v2");
inline bool cooperativePveTotals(const CooperativePveStatistics& value,LONG (&totals)[3]) {
    long long kills=0,level=0,damage=0;
    if(value.mask&~0xffffu)return false;
    for(int i=0;i<bots::kMaxMatchPlayers;++i){const auto& player=value.players[i];bool occupied=(value.mask&(1u<<i))!=0;
        for(LONG counter:player.counters)if(counter<0 || (!occupied && counter))return false;
        if(!std::isfinite(player.damage) || player.damage<0 || player.damage>0x7fffffff || (!occupied && player.damage) ||
           (occupied && (player.counters[2]<1 || player.counters[2]>14)))return false;
        kills+=player.counters[0];level+=player.counters[2];damage+=(LONG)player.damage;
    }
    if(kills>0x7fffffff || damage>0x7fffffff)return false;
    totals[0]=(LONG)kills;totals[1]=(LONG)level;totals[2]=(LONG)damage;return true;
}
inline bool readCooperativePveStatistics(const void* data,size_t bytes,const Profile& profile,
                                         CooperativePveStatistics& result) {
    if(!data || bytes!=sizeof(result) || profile.mode!=6 || profile.pvpSession.empty() ||
       profile.pvpSeat<=0 || profile.pvpSeat>=maxPvpPlayers || !(profile.pvpMask&1) ||
       profile.pvpMask==1 || (profile.pvpMask&~pvpSeatMask) || !(profile.pvpMask&(1u<<profile.pvpSeat)))return false;
    CooperativePveStatistics value;memcpy(&value,data,sizeof(value));
    const auto roster=pveMatchRoster(profile);
    if(value.magic!=0x53505650 || value.version!=2 || value.reserved || value.mask!=roster.fullMask)return false;
    for(int i=0;i<bots::kMaxMatchPlayers;++i){
        bool occupied=(value.mask&(1u<<i))!=0;
        if(value.players[i].id!=(occupied?pveRosterRoleId(profile,roster,i):0) || (occupied && !value.players[i].id))return false;
        for(int j=0;j<i;++j)if(occupied && value.players[i].id==value.players[j].id)return false;
    }
    LONG totals[3];if(!cooperativePveTotals(value,totals))return false;
    result=value;return true;
}
// Build a complete ID-matched batch before publishing any participant's reward.
// The persisted PvP section is also the multiplayer topology for cooperative PVE.
inline bool pveRosterResults(const Profile& profile,const BYTE* records,size_t bytes,
                                  DWORD outcome,pvp::Result (&results)[maxPvpPlayers]) {
    const bool shared=!profile.pvpSession.empty();
    if(profile.mode!=6 || outcome>1 || !records || !bytes || bytes%116 || bytes>bots::kMaxMatchPlayers*116 ||
       (shared && (!(profile.pvpMask&1) || profile.pvpMask==1 || (profile.pvpMask&~pvpSeatMask))))return false;
    const auto roster=pveMatchRoster(profile);
    pvp::Result batch[maxPvpPlayers]={};DWORD found=0;
    for(size_t at=0;at<bytes;at+=116) {
        const BYTE* record=records+at;DWORD id=statWord(record,4);int seat=-1;
        for(int i=0;i<bots::kMaxMatchPlayers;++i)if((roster.fullMask&(1u<<i)) && pveRosterRoleId(profile,roster,i)==id){
            if(seat>=0)return false;seat=i;
        }
        if(seat<0 || !id || (found&(1u<<seat)))return false;
        DWORD xp=statWord(record,8),gold=statWord(record,28);
        if(xp>10000000 || gold>10000000 || statWord(record,72)!=6)return false;
        found|=1u<<seat;
        if(roster.botMask&(1u<<seat))continue;
        auto reward=pveRewards(shared?profile.pvpSession+L"-"+std::to_wstring(id):profile.session,xp,gold);
        batch[seat]={id,reward.experience,reward.gold,outcome==0?1u:0u,1};
        batch[seat].stats=nativeBattleStats(record,6,outcome==0?1:0);
    }
    if(found!=roster.fullMask)return false;
    memcpy(results,batch,sizeof(batch));return true;
}
inline bool cooperativePveResults(const Profile& profile,const BYTE* records,size_t bytes,
                                  DWORD outcome,pvp::Result (&results)[maxPvpPlayers]) {
    return !profile.pvpSession.empty() && pveRosterResults(profile,records,bytes,outcome,results);
}
}
