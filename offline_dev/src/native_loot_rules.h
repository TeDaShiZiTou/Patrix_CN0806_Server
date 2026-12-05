#pragma once
struct NativeLootReward {DWORD weight=0,item=0,gold=0,days=0,quantity=1,duplicateGold=0;};
static std::vector<NativeLootReward> defaultLootRewards(bool currency) {
    if(currency)return {{5000,0,500},{3000,0,1000},{1500,0,2000},{400,0,5000},{100,0,10000}};
    // User-authorized offline balance. Historical server weights are unavailable.
    return {{4000,0,500},{2500,0,1000},{1500,0,2000},{700,412004,0,1},
        {700,412005,0,1},{300,3111000,0,3,1,500},{200,230154600,0,7,1,1000},{100,0,10000}};
}
static bool lootNumber(const std::wstring& path,const std::wstring& section,const wchar_t* key,DWORD fallback,DWORD& value) {
    auto raw=specialRead(path,section.c_str(),key);if(raw.empty()){value=fallback;return true;}
    if(raw.size()>10 || raw.find_first_not_of(L"0123456789")!=raw.npos)return false;
    ULONGLONG number=_wcstoui64(raw.c_str(),nullptr,10);if(number>0xffffffffu)return false;value=(DWORD)number;return true;
}
static bool lootRewards(DWORD box,std::vector<NativeLootReward>& rewards,DWORD& total) {
    rewards.clear();total=0;
    if(box!=414010 && (box<414019 || box>414039))return false;
    std::wstring path=std::wstring(root)+L"\\RebornData\\lucky-box-rules.ini";
    DWORD attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES) {
        if(GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND)return false;
        rewards=defaultLootRewards(box==414010);
    } else {
        DWORD version=0,count=0;
        if(!lootNumber(path,L"Rules",L"Version",0,version) || version!=1)return false;
        auto pool=specialRead(path,(L"Box"+std::to_wstring(box)).c_str(),L"Pool");
        if(pool.empty())pool=box==414010?L"RandomGold":L"Lucky";
        if(pool.size()>32 || pool.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=pool.npos ||
           !lootNumber(path,pool,L"Count",0,count) || !count || count>128)return false;
        for(DWORD i=1;i<=count;++i) {
            NativeLootReward reward;auto section=pool+L"."+std::to_wstring(i);
            if(!lootNumber(path,section,L"Weight",0,reward.weight) || !lootNumber(path,section,L"Item",0,reward.item) ||
               !lootNumber(path,section,L"Gold",0,reward.gold) || !lootNumber(path,section,L"Days",0,reward.days) ||
               !lootNumber(path,section,L"Quantity",1,reward.quantity) || !lootNumber(path,section,L"DuplicateGold",0,reward.duplicateGold))return false;
            rewards.push_back(reward);
        }
    }
    total=0;
    for(const auto& reward:rewards) {
        if(!reward.weight || reward.weight>1000000 || total>1000000-reward.weight || reward.gold>10000000 ||
           reward.duplicateGold>10000000 || reward.days>3650 || !reward.quantity || reward.quantity>1000 || (!reward.item && !reward.gold))return false;
        if(reward.item) {
            auto item=nativeShopItem(reward.item);
            if(box==414010 || !item || !item->shopVisible || specialOpenable(reward.item) ||
               (item->group!=4 && (reward.quantity!=1 || !reward.duplicateGold)))return false;
        }else if(reward.days || reward.quantity!=1 || reward.duplicateGold)return false;
        total+=reward.weight;
    }
    return total!=0;
}
static const NativeLootReward* lootSelect(const std::vector<NativeLootReward>& rewards,DWORD roll) {
    for(const auto& reward:rewards){if(roll<reward.weight)return &reward;roll-=reward.weight;}return nullptr;
}
static bool lootRoll(DWORD total,DWORD& roll) {
    if(!total)return false;unsigned random=0;ULONGLONG limit=(0x100000000ULL/total)*total;
    do{if(rand_s(&random)!=0)return false;}while(ULONGLONG(random)>=limit);
    roll=random%total;return true;
}
