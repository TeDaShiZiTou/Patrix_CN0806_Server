#pragma once
#include "native_shop_catalog.h"
#include <cwchar>
// Compatibility masks follow the retail item descriptions. Numeric bonuses
// are explicit offline balance values; the retail server effect table is absent.
static DWORD enhanceKind(DWORD id) {
    auto item=nativeShopItem(id);if(!item)return 0;
    if(item->group==1)return 64;
    // The original fire/water weapons occupy the sidearm slot and are named
    // lighter/pipe/syringe, so name matching or primary-only filtering misses them.
    if(item->group==2 && id/10000000==22) {
        if((id%10000)/100==60)return 16;
        if((id%10000)/100==63)return 32;
    }
    if(item->group!=2 || id/10000000!=21)return 0;
    if(wcsstr(item->name,L"冲锋") || wcsstr(item->name,L"微冲"))return 1;
    if(wcsstr(item->name,L"步枪"))return 2;
    if(wcsstr(item->name,L"霰弹"))return 4;
    if(wcsstr(item->name,L"狙击"))return 8;
    if(wcsstr(item->name,L"火"))return 16;
    if(wcsstr(item->name,L"水"))return 32;return 0;
}
static DWORD enhanceEffect(DWORD id){return (id%10000)/100;}
static DWORD enhanceMask(DWORD id) {
    auto item=nativeShopItem(id);if(!item || item->group!=3)return 0;
    if(id/100000==34)return 64;
    if(id/100000==32)return 8;
    switch(enhanceEffect(id)) {
    case 10:case 11:return 15;
    case 12:case 13:case 14:return 3;
    case 15:return 2;
    case 16:return id%100?4:3;
    case 17:return 7;
    case 18:return 16|32;
    default:return 0;
    }
}
static bool enhanceCompatible(DWORD improve,DWORD target) {
    if(!(enhanceMask(improve)&enhanceKind(target)))return false;
    if(improve/100000==32) {
        auto item=nativeShopItem(target);
        return item && wcsstr(item->name,improve%100?L"战圣":L"战神")!=nullptr;
    }return true;
}
inline int resolveEnhanceSeat(bool isSharedBattle,bool isBotMatch,bool isSoloCleanPvP,
    DWORD roleId,DWORD localRoleId,DWORD botRoleIdBase,
    DWORD pvpMask,const DWORD* pvpIds,int maxSeats) {
    if(botRoleIdBase && roleId>=botRoleIdBase)return -1;
    if(!isSharedBattle) {
        if(isBotMatch || isSoloCleanPvP)return roleId==localRoleId?0:-1;
        return 0;
    }
    if(!pvpIds || maxSeats<=0)return -1;
    for(int seat=0;seat<maxSeats;++seat) {
        if((pvpMask&(1u<<seat)) && pvpIds[seat]==roleId)return seat;
    }
    return -1;
}
