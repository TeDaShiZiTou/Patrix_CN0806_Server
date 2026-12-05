#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "shop_catalog.h"
#include "pvp_limits.h"

namespace reborn {
inline const wchar_t* slotNames[] = {L"主武器", L"副武器", L"近战武器", L"投掷武器"};
inline const wchar_t* mapNames[] = {L"StormWind", L"StarWar", L"HongKong", L"Dust", L"Naruto", L"Mario", L"Onepiece", L"QWD1", L"Training"};
inline const ShopItem* itemAt(int index) {
    for (const auto& item : shopItems) if (item.index == index) return &item;
    return nullptr;
}
struct Profile {
    std::wstring name = L"Player";
    int scene = 4;
    int mode = 0;
    int difficulty = 0;
    int overCondition = 0;
    int itemMode = 0;
    int botTargetPlayers = 0;
    DWORD avatar = 150179999;
    int weapons[4] = {6, 21, 20, 19};
    DWORD equippedItems[4] = {};
    DWORD inventoryMask=0;
    std::vector<DWORD> inventoryItems[maxPvpPlayers];
    DWORD enhancements[maxPvpPlayers][5][4] = {};
    DWORD experience=0,gold=0;
    DWORD settlementVersion=0,settlementOwner=0;
    DWORD experienceMultiplier=1,goldMultiplier=1;
    std::wstring receiptToken,receiptEndpoint,reentryToken;
    std::wstring session;
    std::wstring pvpSession;
    int pvpSeat=0;
    DWORD pvpMask=3;
    DWORD pvpIds[maxPvpPlayers]={},pvpAvatars[maxPvpPlayers]={},pvpItems[maxPvpPlayers][4]={};
    DWORD pvpTeams[maxPvpPlayers]={};
    std::wstring pvpNames[maxPvpPlayers];
    bool owned[200] = {};
    Profile() { for (int i : weapons) owned[i] = true; }
};
inline std::wstring rootPath() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring result(path);
    return result.substr(0, result.find_last_of(L'\\'));
}
inline std::wstring dataPath() { return rootPath() + L"\\RebornData"; }
inline std::wstring profilePath(const std::wstring& name) {
    unsigned long long hash = 14695981039346656037ULL;
    for (wchar_t ch : name) { hash ^= ch; hash *= 1099511628211ULL; }
    wchar_t file[64];
    swprintf_s(file, L"\\profile-%016llx.ini", hash);
    return dataPath() + file;
}
inline void normalize(Profile& p) {
    if (p.difficulty < 0 || p.difficulty > 2) p.difficulty = 0;
    if (p.overCondition < 0 || p.overCondition > 2) p.overCondition = 0;
    if (p.mode != 0) p.itemMode = 0;
    else p.itemMode = p.itemMode ? 1 : 0;
    if (p.mode != 0 && p.mode != 4 && p.mode != 5 && p.mode != 6) p.botTargetPlayers = 0;
    else if (p.botTargetPlayers < 2) p.botTargetPlayers = 0;
    else if (p.botTargetPlayers > 16) p.botTargetPlayers = 16;
    if (p.mode==6) { if(p.scene!=0 && p.scene!=1 && p.scene!=101) p.scene=0; }
    else if(p.mode==3) { if(p.scene<1001 || p.scene>1004) p.scene=1001; }
    else if (p.scene < 0 || p.scene > 7) p.scene = 4;
    const int defaults[] = {6, 21, 20, 19};
    for (int i = 0; i < 4; ++i) {
        p.owned[defaults[i]] = true;
        auto item = itemAt(p.weapons[i]);
        if (!item || item->slot != i || !p.owned[item->index]) p.weapons[i] = defaults[i];
    }
}
inline bool loadProfile(const std::wstring& path, Profile& p) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    wchar_t value[2048] = {};
    GetPrivateProfileStringW(L"Profile", L"Name", p.name.c_str(), value, 128, path.c_str());
    p.name = value;
    p.scene = GetPrivateProfileIntW(L"Profile", L"Scene", 4, path.c_str());
    p.mode = GetPrivateProfileIntW(L"Profile", L"Mode", 0, path.c_str());
    p.difficulty = GetPrivateProfileIntW(L"Profile", L"Difficulty", 0, path.c_str());
    p.overCondition = GetPrivateProfileIntW(L"Profile", L"OverCondition", 0, path.c_str());
    p.itemMode = GetPrivateProfileIntW(L"Profile", L"ItemMode", 0, path.c_str());
    p.botTargetPlayers = GetPrivateProfileIntW(L"Profile", L"BotTargetPlayers", 0, path.c_str());
    p.avatar = GetPrivateProfileIntW(L"Profile", L"Avatar", 150179999, path.c_str());
    p.experience=GetPrivateProfileIntW(L"Profile",L"Experience",0,path.c_str());
    for(int seat=0;seat<maxPvpPlayers;++seat)for(int slot=0;slot<5;++slot)for(int effect=0;effect<4;++effect) {
        std::wstring key=L"E"+std::to_wstring(seat)+L"_"+std::to_wstring(slot)+L"_"+std::to_wstring(effect);
        p.enhancements[seat][slot][effect]=GetPrivateProfileIntW(L"Enhance",key.c_str(),0,path.c_str());
    }
    p.gold=GetPrivateProfileIntW(L"Profile",L"Gold",0,path.c_str());
    p.settlementVersion=GetPrivateProfileIntW(L"Settlement",L"Version",0,path.c_str());
    p.settlementOwner=GetPrivateProfileIntW(L"Settlement",L"Owner",0,path.c_str());
    p.experienceMultiplier=GetPrivateProfileIntW(L"Settlement",L"ExperienceMultiplier",1,path.c_str());
    p.goldMultiplier=GetPrivateProfileIntW(L"Settlement",L"GoldMultiplier",1,path.c_str());
    GetPrivateProfileStringW(L"Settlement",L"ReceiptToken",L"",value,_countof(value),path.c_str());p.receiptToken=value;
    GetPrivateProfileStringW(L"Settlement",L"ReceiptEndpoint",L"",value,_countof(value),path.c_str());p.receiptEndpoint=value;
    GetPrivateProfileStringW(L"PvP",L"ReentryToken",L"",value,_countof(value),path.c_str());p.reentryToken=value;
    p.inventoryMask=GetPrivateProfileIntW(L"Inventory",L"Mask",0,path.c_str())&pvpSeatMask;
    for(int seat=0;seat<maxPvpPlayers;++seat) {
        std::wstring key=L"Seat"+std::to_wstring(seat);
        GetPrivateProfileStringW(L"Inventory",key.c_str(),L"",value,_countof(value),path.c_str());
        wchar_t* next=nullptr;
        for(wchar_t* token=wcstok_s(value,L",",&next);token;token=wcstok_s(nullptr,L",",&next)) {
            wchar_t* end=nullptr;unsigned long item=wcstoul(token,&end,10);
            if(end==token || *end)continue;
            for(const auto& entry:shopItems)if((DWORD)entry.item==item){
                bool duplicate=false;for(DWORD existing:p.inventoryItems[seat])if(existing==item)duplicate=true;
                if(!duplicate)p.inventoryItems[seat].push_back(item);break;
            }
        }
    }
    GetPrivateProfileStringW(L"Profile",L"Session",L"",value,_countof(value),path.c_str());p.session=value;
    GetPrivateProfileStringW(L"PvP",L"Session",L"",value,_countof(value),path.c_str());p.pvpSession=value;
    p.pvpSeat=GetPrivateProfileIntW(L"PvP",L"Seat",0,path.c_str());
    p.pvpMask=GetPrivateProfileIntW(L"PvP",L"Mask",3,path.c_str());
    if(!p.pvpSession.empty() && (p.pvpSeat<0 || p.pvpSeat>=maxPvpPlayers || !(p.pvpMask&1) || p.pvpMask&~pvpSeatMask || !(p.pvpMask&(1u<<p.pvpSeat)) || p.pvpMask==1))return false;
    for(int i=0;i<maxPvpPlayers;++i) {
        std::wstring prefix=L"Player"+std::to_wstring(i);
        GetPrivateProfileStringW(L"PvP",(prefix+L"Name").c_str(),L"",value,_countof(value),path.c_str());p.pvpNames[i]=value;
        p.pvpIds[i]=GetPrivateProfileIntW(L"PvP",(prefix+L"Id").c_str(),(p.pvpMask&(1u<<i))?i+1:0,path.c_str());
        p.pvpTeams[i]=GetPrivateProfileIntW(L"PvP",(prefix+L"Team").c_str(),0,path.c_str());
        p.pvpAvatars[i]=GetPrivateProfileIntW(L"PvP",(prefix+L"Avatar").c_str(),150179999,path.c_str());
        for(int j=0;j<4;++j)p.pvpItems[i][j]=GetPrivateProfileIntW(L"PvP",(prefix+L"Item"+std::to_wstring(j)).c_str(),0,path.c_str());
    }
    if(!p.pvpSession.empty())for(int i=0;i<maxPvpPlayers;++i)if(p.pvpMask&(1u<<i)){
        if(!p.pvpIds[i])return false;
        for(int j=0;j<i;++j)if((p.pvpMask&(1u<<j)) && p.pvpIds[i]==p.pvpIds[j])return false;
    }
    GetPrivateProfileStringW(L"Profile", L"Owned", L"6,21,20,19", value, 2048, path.c_str());
    wchar_t* next = nullptr;
    for (wchar_t* token = wcstok_s(value, L",", &next); token; token = wcstok_s(nullptr, L",", &next)) {
        wchar_t* end = nullptr;
        long index = wcstol(token, &end, 10);
        if (end != token && !*end && index >= 0 && index < 200 && itemAt(index)) p.owned[index] = true;
    }
    for (int i = 0; i < 4; ++i) {
        wchar_t key[16]; swprintf_s(key, L"Weapon%d", i);
        p.weapons[i] = GetPrivateProfileIntW(L"Profile", key, p.weapons[i], path.c_str());
        swprintf_s(key,L"Item%d",i);
        p.equippedItems[i]=GetPrivateProfileIntW(L"Profile",key,0,path.c_str());
    }
    normalize(p);
    return true;
}
inline bool atomicText(const std::wstring& path, const std::wstring& content) {
    std::wstring temp = path + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    WORD bom = 0xfeff;
    DWORD count = 0, size = (DWORD)(content.size() * sizeof(wchar_t));
    bool ok = WriteFile(file, &bom, 2, &count, nullptr) && count == 2;
    ok = ok && WriteFile(file, content.data(), size, &count, nullptr) && count == size;
    ok = ok && FlushFileBuffers(file);
    CloseHandle(file);
    if (ok) ok = MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}
inline bool saveProfile(const std::wstring& path, const Profile& p) {
    if (!CreateDirectoryW(dataPath().c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    std::wstring text = L"[Profile]\r\nVersion=2\r\nName=" + p.name + L"\r\nScene=" + std::to_wstring(p.scene) + L"\r\nMode="+std::to_wstring(p.mode)+L"\r\nDifficulty="+std::to_wstring(p.difficulty)+L"\r\nAvatar="+std::to_wstring(p.avatar)+L"\r\nOwned=";
    for (int i = 0; i < 200; ++i) if (p.owned[i]) text += std::to_wstring(i) + L",";
    text += L"\r\n";
    text+=L"Experience="+std::to_wstring(p.experience)+L"\r\nGold="+std::to_wstring(p.gold)+L"\r\nSession="+p.session+L"\r\n";
    text+=L"OverCondition="+std::to_wstring(p.overCondition)+L"\r\n";
    text+=L"ItemMode="+std::to_wstring(p.itemMode)+L"\r\n";
    text+=L"BotTargetPlayers="+std::to_wstring(p.botTargetPlayers)+L"\r\n";
    for (int i = 0; i < 4; ++i) text += L"Weapon" + std::to_wstring(i) + L"=" + std::to_wstring(p.weapons[i]) + L"\r\n";
    for (int i = 0; i < 4; ++i) text += L"Item" + std::to_wstring(i) + L"=" + std::to_wstring(p.equippedItems[i]) + L"\r\n";
    if(p.settlementVersion)text+=L"[Settlement]\r\nVersion="+std::to_wstring(p.settlementVersion)+L"\r\nOwner="+std::to_wstring(p.settlementOwner)+L"\r\nExperienceMultiplier="+std::to_wstring(p.experienceMultiplier)+L"\r\nGoldMultiplier="+std::to_wstring(p.goldMultiplier)+L"\r\n";
    if(p.settlementVersion && !p.receiptToken.empty())text+=L"ReceiptToken="+p.receiptToken+L"\r\nReceiptEndpoint="+p.receiptEndpoint+L"\r\n";
    text+=L"[Inventory]\r\nMask="+std::to_wstring(p.inventoryMask)+L"\r\n";
    for(int seat=0;seat<maxPvpPlayers;++seat){
        text+=L"Seat"+std::to_wstring(seat)+L"=";
        for(DWORD item:p.inventoryItems[seat])text+=std::to_wstring(item)+L",";
        text+=L"\r\n";
    }
    if(!p.pvpSession.empty()) {
        text+=L"[PvP]\r\nSession="+p.pvpSession+L"\r\nSeat="+std::to_wstring(p.pvpSeat)+L"\r\nMask="+std::to_wstring(p.pvpMask)+L"\r\n";
        if(!p.reentryToken.empty())text+=L"ReentryToken="+p.reentryToken+L"\r\n";
        for(int i=0;i<maxPvpPlayers;++i) {
            std::wstring prefix=L"Player"+std::to_wstring(i);
            text+=prefix+L"Name="+p.pvpNames[i]+L"\r\n"+prefix+L"Id="+std::to_wstring(p.pvpIds[i])+L"\r\n"+prefix+L"Avatar="+std::to_wstring(p.pvpAvatars[i])+L"\r\n";
            text+=prefix+L"Team="+std::to_wstring(p.pvpTeams[i])+L"\r\n";
            for(int j=0;j<4;++j)text+=prefix+L"Item"+std::to_wstring(j)+L"="+std::to_wstring(p.pvpItems[i][j])+L"\r\n";
        }
    }
    text+=L"[Enhance]\r\n";
    for(int seat=0;seat<maxPvpPlayers;++seat)for(int slot=0;slot<5;++slot)for(int effect=0;effect<4;++effect)
        text+=L"E"+std::to_wstring(seat)+L"_"+std::to_wstring(slot)+L"_"+std::to_wstring(effect)+L"="+std::to_wstring(p.enhancements[seat][slot][effect])+L"\r\n";
    return atomicText(path, text);
}
}
