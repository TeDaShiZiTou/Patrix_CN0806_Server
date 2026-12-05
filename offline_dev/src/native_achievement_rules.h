#pragma once
#include "native_achievement_catalog.h"
#include "battle_stats.h"
#include <array>
#include <set>

static const NativeAchievementSpec* achievementSpec(DWORD code) {
    for(const auto& s:nativeAchievements)if(s.code==code)return &s;return nullptr;
}
static bool achievementKindSupported(DWORD kind) {
    // These switches are present in 0x4107F0 / 0x410FD0 / 0x410640.
    // Rank and spending thresholds are in the shipped HonourListFile. Their
    // missing server evaluator is reconstructed from recorded account state.
    return kind==1 || (kind>=10 && kind<=37);
}
static bool achievementKindAutoEvaluated(DWORD kind) {
    // Kind 34 is a reciprocal-friend count backed by both persisted friend
    // lists. Relationship conditions are enabled by exact catalogue code so
    // current-partner rows and lifetime history rows use distinct evidence.
    return achievementKindSupported(kind) && kind<=34;
}
static bool achievementSpecAutoEvaluated(const NativeAchievementSpec& spec) {
    if(achievementKindAutoEvaluated(spec.kind))return true;
    // Current relationships are checked against reciprocal account state;
    // lifetime rows use separately persisted, distinct partner histories.
    return spec.code==4037 || spec.code==4038 || spec.code==4039 || spec.code==4040 || spec.code==4041;
}
static DWORD achievementStars(const std::set<DWORD>& earned) {
    DWORD total=0;for(DWORD code:earned){auto s=achievementSpec(code);if(s)total+=s->stars;}return total;
}
static std::string achievementBitmap(const std::set<DWORD>& earned) {
    std::string bits(64,'\0');for(DWORD code:earned){auto s=achievementSpec(code);if(s)bits[s->index/8]|=(char)(1u<<(s->index%8));}return bits;
}
static DWORD nativeAchievementWeaponKind(DWORD id) {
    auto item=nativeShopItem(id);if(!item || item->group!=2)return item && item->group==1?64:0;
    // Native checker's knife and ordinary pistol bits are distinct from the
    // enhancement mask. Their slots are confirmed by shipped weaponlist.xml.
    if(id/10000000==23)return 128;
    if(id/10000000==22){DWORD enhanced=enhanceKind(id);return enhanced?enhanced:256;}
    return enhanceKind(id);
}
struct NativeAchievementValues {std::array<LONGLONG,38> value={};};
static NativeAchievementValues achievementCombatValues(const reborn::CombatHistory& combat) {
    NativeAchievementValues v;
    v.value[20]=combat.bestWinStreak;
    for(const auto& entry:combat.modes){v.value[10]+=entry.second.games;v.value[11]+=entry.second.wins;v.value[21]+=entry.second.deaths;
        if(!entry.first){v.value[12]=entry.second.kills;v.value[13]=entry.second.wins;}}
    const DWORD blades[]={230234608,230224607,230244609,230264611,230274612,230254610,230284613,230214606,230294614,230154600,230164601,230174602,230184603,230194604,230204605,230294615,230314618,230324619,230304617};
    for(const auto& entry:combat.weapons){const auto& w=entry.second;DWORD kind=nativeAchievementWeaponKind(w.item);
        DWORD condition=kind==128?14:kind==1?15:kind==2?16:kind==4?17:kind==8?18:kind==256?19:0;
        if(condition)v.value[condition]+=w.kills;v.value[32]+=w.finishers;
        for(DWORD id:blades)if(id==w.item){v.value[33]+=w.finishers;break;}}
    return v;
}
