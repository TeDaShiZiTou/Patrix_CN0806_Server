#pragma once
static void testLootRules(const std::wstring& fixture) {
    const std::wstring path=fixture+L"\\RebornData\\lucky-box-rules.ini";
    std::vector<NativeLootReward> rewards;DWORD total=0;
    check(lootRewards(414020,rewards,total) && total==10000 && rewards.size()==8,"missing config uses documented offline lucky pool");
    DWORD start=0;bool bounds=true;
    for(const auto& reward:rewards){bounds=bounds && lootSelect(rewards,start)==&reward && lootSelect(rewards,start+reward.weight-1)==&reward;start+=reward.weight;}
    check(bounds && !lootSelect(rewards,total),"weighted selection covers every interval with no extra outcome");
    check(lootRewards(414010,rewards,total) && rewards.size()==5 && total==10000,"reusing reward output clears previous pool");
    bool rolls=true;for(int i=0;i<1000;++i){DWORD roll=0;rolls=rolls && lootRoll(total,roll) && roll<total;}
    check(rolls && !lootRoll(0,total),"system random source returns bounded rolls and rejects empty pools");
    const auto initial=specialState;DWORD initialGold=accountGold;auto initialOwned=ownedItems;auto initialCounts=itemCounts;
    auto configure=[&](const std::wstring& entry){check(reborn::atomicText(path,L"[Rules]\r\nVersion=1\r\n[Lucky]\r\nCount=1\r\n[Lucky.1]\r\n"+entry),"write isolated deterministic offline loot pool");};
    specialGrant(414020);check(saveAccount(),"save isolated lucky box");
    for(const auto& invalid:{L"Weight=0\r\nGold=500\r\n",L"Weight=-1\r\nGold=500\r\n",L"Weight=1\r\nItem=414020\r\n",L"Weight=1\r\nItem=999999\r\n",L"Weight=1\r\nItem=3111000\r\n",L"Weight=1\r\nGold=500\r\nQuantity=2\r\n"}) {
        configure(invalid);auto before=specialState;DWORD gold=accountGold,count=itemCounts.at(414020);
        check(!specialOpen(414020) && accountGold==gold && itemCounts.at(414020)==count && specialState.nextBoxOpen==before.nextBoxOpen,"invalid loot config preserves box, balance and receipt serial");
    }
    configure(L"Weight=1\r\nGold=500\r\n");
    DWORD gold=accountGold;accountGold=0x7fffffff;
    check(!specialOpen(414020) && accountGold==0x7fffffff && itemCounts.at(414020)==1,"currency overflow preserves the unopened box");accountGold=gold;
    auto file=accountFile;accountFile=fixture+L"\\missing\\loot.ini";DWORD serial=specialState.nextBoxOpen;
    check(!specialOpen(414020) && accountGold==gold && itemCounts.at(414020)==1 && specialState.nextBoxOpen==serial,"failed atomic loot save rolls back money, inventory and audit");accountFile=file;
    check(specialOpen(414020) && accountGold==gold+500 && !ownedItems.count(414020) && specialState.boxHistory.back().gold==500,"configured gold is committed with one consumed box and receipt");
    auto restored=readSpecialState(file);check(restored.nextBoxOpen==serial+1 && restored.boxHistory.back().serial==serial && restored.boxHistory.back().box==414020,"loot receipt and next serial survive disk reload");
    configure(L"Weight=1\r\nItem=412004\r\nDays=1\r\nQuantity=2\r\n");
    specialGrant(414020);DWORD count=itemCounts[412004];specialState.expires[412004]=specialNow()+86400;ULONGLONG expires=specialState.expires[412004];
    check(specialOpen(414020) && itemCounts[412004]==count+2 && specialState.expires[412004]==expires+86400 && specialState.boxHistory.back().quantity==2,"configured stacked reward grants quantity and extends one duration");
    specialGrant(414020);itemCounts[412004]=1000000;
    check(!specialOpen(414020) && itemCounts[412004]==1000000 && itemCounts.at(414020)==1,"full reward stack preserves container and existing inventory");
    configure(L"Weight=1\r\nItem=3111000\r\nDays=3\r\nDuplicateGold=750\r\n");specialGrant(3111000);gold=accountGold;
    check(specialOpen(414020) && accountGold==gold+750 && !specialState.expires.count(3111000) && specialState.boxHistory.back().gold==750 && !specialState.boxHistory.back().item,"permanent duplicate uses configured compensation without downgrading ownership");
    ownedItems.erase(3111000);specialGrant(414020);
    check(specialOpen(414020) && specialActive(3111000) && specialState.expires.count(3111000) && specialState.boxHistory.back().item==3111000 && specialState.boxHistory.back().days==3,"new item reward persists its real item and duration");
    check(!lootRewards(414010,rewards,total),"random currency box cannot silently use a lucky item pool");
    check(DeleteFileW(path.c_str())!=FALSE,"remove disposable loot configuration");
    specialState=initial;accountGold=initialGold;ownedItems=initialOwned;itemCounts=initialCounts;check(saveAccount(),"restore isolated account after loot boundary tests");
}
