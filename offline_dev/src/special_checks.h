#pragma once
#include "loot_checks.h"
static void testSpecialItems() {
    std::wstring savedRoot=root;
    std::wstring fixture=reborn::rootPath()+L"\\special-checks-"+std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(fixture.c_str(),nullptr);CreateDirectoryW((fixture+L"\\RebornData").c_str(),nullptr);wcscpy_s(root,fixture.c_str());
    loadAccount("SpecialSender");check(createAccountCharacter("SpecialSender",77,150179999),"create isolated special-item sender");
    std::wstring senderFile=accountFile;DWORD sender=localUserId;
    loadAccount("SpecialRecipient");check(createAccountCharacter("SpecialRecipient",77,150179999),"create isolated special-item recipient");
    std::wstring receiverFile=accountFile;DWORD receiver=localUserId;
    loadAccount("SpecialSender");
    check(specialAccounts().size()==2,"enumerate only created local accounts");
    check(specialBonus(false)==1 && specialBonus(true)==1,"no bonus without card");
    check(specialGrant(412004) && specialBonus(false)==2 && specialBonus(true)==1,"experience card applies exactly double experience");
    specialGrant(412006);specialGrant(412005);specialGrant(412007);
    check(specialBonus(false)==2 && specialBonus(true)==2,"multiple bonus cards never multiply above two");
    specialState.expires[412004]=specialNow()-1;specialState.expires[412006]=specialNow()-1;
    check(specialBonus(false)==1 && specialBonus(true)==2,"expired experience cards cannot affect settlement");
    specialState.expires.erase(412004);specialState.expires.erase(412006);
    const DWORD packs[]={414013,414014,414015,414018};
    const DWORD rewards[][4]={{3111000,3211601,3418000,0},{3111100,3211600,3418000,0},{3111000,3111100,3418000,0},{211141207,220024100,230024700,240145100}};
    for(int i=0;i<4;++i) {
        for(DWORD id:rewards[i])if(id){ownedItems.erase(id);specialState.expires.erase(id);}
        specialGrant(packs[i]);specialGrant(packs[i]);check(saveAccount() && specialOpen(packs[i]) && itemCounts.at(packs[i])==1,"opening consumes one pack from stack");
        for(int j=0;j<4;++j)if(DWORD id=rewards[i][j]) {
            DWORD days=i==3?(j==0?7:30):3;ULONGLONG expires=specialState.expires[id],now=specialNow();
            check(ownedItems.count(id) && expires>=now+days*86400-2 && expires<=now+days*86400,"pack grants original item and duration");
        }
        check(specialOpen(packs[i]) && !ownedItems.count(packs[i]) && !itemCounts.count(packs[i]) && !specialOpen(packs[i]),"last pack removed and cannot reopen");
    }
    specialGrant(3111000);specialGrant(414013);check(specialOpen(414013) && !specialState.expires.count(3111000),"temporary pack reward cannot downgrade permanent ownership");
    std::wstring good=accountFile;specialGrant(414009);DWORD beforeGold=accountGold;
    accountFile=fixture+L"\\missing\\account.ini";
    check(!specialOpen(414009) && itemCounts.at(414009)==1 && accountGold==beforeGold,"failed opening save preserves container and gold");accountFile=good;
    const DWORD fixed[][2]={{414006,1000},{414007,5000},{414008,10000},{414009,100000},{414040,500},{414041,1000},{414042,5000},{414043,10000}};
    for(const auto& box:fixed){specialGrant(box[0]);DWORD g=accountGold;check(specialOpen(box[0]) && accountGold==g+box[1] && nativeShopItem(box[0])->goldPrice>=box[1],"fixed currency container grants exact amount without shop arbitrage");}
    testLootRules(fixture);
    for(DWORD id=414019;id<=414039;++id){specialGrant(id);DWORD serial=specialState.nextBoxOpen;check(specialOpen(id) && specialState.boxHistory.back().serial==serial && specialState.boxHistory.back().box==id && (specialState.boxHistory.back().gold || specialState.boxHistory.back().item),"every legacy lucky-box ID commits one configured reward and audit receipt");}
    auto gift=[&](DWORD item,DWORD to,const std::string& name){BYTE cmd[112]={};field<WORD>(cmd,28)=item<=0xffffff?4:1;field<DWORD>(cmd,32)=item;field<DWORD>(cmd,36)=to;text(cmd+40,name);text(cmd+68,ansi(L"中文礼物"));specialSendGift(cmd);};
    DWORD gold=accountGold;gift(414013,receiver,"SpecialRecipient");
    check(specialState.outbox.size()==1 && accountGold==gold-nativeShopItem(414013)->goldPrice,"gift debit and durable outbox commit together");
    gold=accountGold;gift(414013,sender,"SpecialSender");gift(414013,0,"NoSuchCharacter");
    check(specialState.outbox.size()==1 && accountGold==gold,"self and nonexistent recipient cannot charge");
    accountFile=fixture+L"\\missing\\account.ini";gift(414013,receiver,"SpecialRecipient");check(specialState.outbox.size()==1 && accountGold==gold,"failed gift save rolls back debit and outgoing delivery");accountFile=good;
    gift(414017,receiver,"SpecialRecipient");check(specialState.outbox.size()==1 && accountGold==gold,"unconfirmed intimacy gift rejected without charging");
    loadAccount("SpecialRecipient");auto incoming=specialIncoming();check(incoming.size()==1 && incoming[0].gift.message==ansi(L"中文礼物"),"offline gift delivered with Chinese message");DWORD mail=incoming[0].mail;
    accountFile=fixture+L"\\missing\\receiver.ini";
    check(!specialClaim(mail) && !ownedItems.count(414013) && specialState.receipts.empty(),"failed receipt save rolls back grant and claim marker");accountFile=receiverFile;
    check(specialClaim(mail) && itemCounts.at(414013)==1 && specialIncoming().empty(),"native mail claim atomically grants item and records receipt");
    loadAccount("SpecialRecipient");check(!specialClaim(mail) && itemCounts.at(414013)==1,"relogin and repeated claim cannot duplicate gift");
    specialState.partner=sender;specialState.friends[sender]=3;check(saveAccount(),"persist reciprocal partner fixture");
    loadAccount("SpecialSender");specialState.partner=receiver;specialState.friends[receiver]=3;check(saveAccount(),"persist sending partner fixture");gift(414017,receiver,"SpecialRecipient");
    check(specialState.outbox.size()==2 && specialState.affection[receiver]==10,"confirmed partner gift applies specified sender affection");
    loadAccount("SpecialRecipient");incoming=specialIncoming();check(incoming.size()==1 && specialClaim(incoming[0].mail) && specialState.affection[sender]==10,"partner gift claim applies receiver affection once");
    loadAccount("SpecialSender");gift(414017,receiver,"SpecialRecipient");
    loadAccount("SpecialRecipient");check(specialRemoveFriend(sender,true),"block partner after old gift was sent");incoming=specialIncoming();
    check(incoming.size()==1 && specialClaim(incoming[0].mail) && specialState.blacklist.count(sender) && !specialState.friends.count(sender) && !specialState.affection.count(sender) && !specialState.partner,"claiming old gift never restores blocked friendship, intimacy or partner");
    check(!specialCreateTeam("NoBadge"),"creating team without badge rejected");specialGrant(414011);check(saveAccount(),"persist team badge");
    accountFile=fixture+L"\\missing\\team.ini";check(!specialCreateTeam("RebornTeam") && specialActive(414011) && !specialState.team,"failed team save retains badge");accountFile=receiverFile;
    check(specialCreateTeam("RebornTeam") && specialState.team==receiver && !ownedItems.count(414011),"native team creation persists ownership and consumes one badge");
    specialGrant(414011);check(!specialCreateTeam("OtherTeam") && specialActive(414011),"duplicate team creation does not consume badge");
    specialGrant(414012);std::string invalid="not an image";check(!specialUpdateIcon(receiver,1,invalid) && specialActive(414012),"malformed team icon cannot consume badge");
    std::string png=specialUnhex(L"89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000b49444154789c636000020000050001a5f645400000000049454e44ae426082");
    check(specialValidImage(png),"full PNG decode validates badge image");
    check(!specialValidImage(png.substr(0,24)),"header-only corrupt image rejected");
    check(!specialUpdateIcon(sender,1,png) && specialActive(414012),"foreign team icon edit retains badge");
    check(specialUpdateIcon(receiver,123,png) && !ownedItems.count(414012),"valid native team icon update consumes exactly one badge");
    DWORD iconHash=0;std::string compatiblePng=png;
    check(specialCompatibleIcon(compatiblePng,iconHash) && compatiblePng.size()>=100 && specialValidImage(compatiblePng),"small PNG receives valid ancillary padding for native tail hash");
    loadAccount("SpecialRecipient");check(specialState.team==receiver && specialState.teamIcon==compatiblePng && specialState.iconHash==iconHash,"team name, ownership and native icon hash survive relogin");
    check(WritePrivateProfileStringW(L"Special",L"IconHash",L"123",accountFile.c_str())!=0,"legacy wrong icon hash fixture");
    check(WritePrivateProfileStringW(L"Special",L"TeamIcon",specialHex(png).c_str(),accountFile.c_str())!=0,"legacy short icon fixture");
    check(loadAccount("SpecialRecipient") && specialState.teamIcon==compatiblePng && specialState.iconHash==iconHash && !specialActive(414012) && GetPrivateProfileIntW(L"Special",L"IconHash",0,accountFile.c_str())==iconHash,"legacy short icon and hash repaired without another badge");
    NativeAccountRecord iconOwner;iconOwner.id=receiver;iconOwner.special=specialState;BYTE teamRow[44]={};specialTeamBase(teamRow,iconOwner);
    check(field<DWORD>(teamRow,4)==receiver && field<DWORD>(teamRow,8)==0 && field<DWORD>(teamRow,12)==iconHash,"unranked native team does not display leader ID as rank");
    loadAccount("SpecialSender");specialGrant(414011);check(!specialCreateTeam("RebornTeam") && specialActive(414011),"duplicate team name from different account rejected without charging");
    BYTE sysRow[20]={};specialGrant(414010);specialGrant(414010);specialSysInventoryRow(sysRow,414010);
    check(field<DWORD>(sysRow,8)==2 && field<DWORD>(sysRow,12)==414010 && field<DWORD>(sysRow,16)==specialMinutes(414010),"native sys-item quantity and expiry occupy verified distinct fields");
    specialState.expires[414010]=specialNow()+180;specialSysInventoryRow(sysRow,414010);
    check(field<DWORD>(sysRow,8)==2 && field<DWORD>(sysRow,16)==3,"native three-minute expiry remains independent of two-unit quantity");
    check(!enhanceCompatible(3111500,220014000) && enhanceCompatible(3111500,210041500) && !enhanceCompatible(3418000,210041500) && enhanceCompatible(3418000,150179999),"native description restricts scope to rifles and health to clothing");
    specialGrant(3111200);BYTE nativeEnhance[40]={};field<WORD>(nativeEnhance,4)=0x7033;field<DWORD>(nativeEnhance,28)=3111200;field<DWORD>(nativeEnhance,32)=210041500;sendLocal(nullptr,nullptr,nativeEnhance);
    check(specialState.bindings[3111200]==210041500,"retail 7033 request decodes source card before target weapon");
    check(specialMinutes(3111200)<=0x7fffffffu/60 && specialMinutes(414011)>0,"permanent inventory has a bounded positive display duration");
    check(enhanceCompatible(3211600,210113000) && !enhanceCompatible(3211600,210123100) && enhanceCompatible(3211601,210123100),"specific sniper cards distinguish Warsoul and Warholy");
    specialGrant(3111000);specialGrant(3418000);
    check(specialEnhance(210041500,3111000) && specialState.bindings[3111000]==210041500,"owned valid card binds to owned native weapon");
    BYTE weaponRow[52]={},improveRow[20]={};enhanceInventoryRow(weaponRow,210041500);enhanceInventoryRow(improveRow,3111000);
    check(field<DWORD>(improveRow,12)==210041500 && field<BYTE*>(weaponRow,44)-field<BYTE*>(weaponRow,40)==8 && *field<DWORD*>(weaponRow,40)==3111000,"native inventory exposes both binding direction and attached-card vector");
    check(!specialEnhance(220014000,3418000) && !specialEnhance(0xffffffffu,3111000),"incompatible and nonexistent enhancement targets rejected");
    specialGrant(3101000);check(specialEnhance(210041500,3101000) && !specialState.bindings.count(3111000) && specialActive(3111000),"same effect replacement unbinds previous card without destroying ownership");
    specialGrant(210051600);auto savedBindings=specialState.bindings;accountFile=fixture+L"\\missing\\enhance.ini";
    check(!specialEnhance(210051600,3101000) && specialState.bindings==savedBindings,"failed binding save restores all previous attachments");accountFile=senderFile;
    check(specialEnhance(210051600,3101000) && specialState.bindings[3101000]==210051600,"card rebinds to new compatible weapon without duplicate attachment");
    specialState.expires[3101000]=specialNow()-1;enhanceInventoryRow(improveRow,3101000);check(field<DWORD>(improveRow,12)==0 && !specialEnhance(210041500,3101000),"expired card cannot bind or appear active in inventory");
    check(saveAccount(),"persist enhancement bindings and expiry");loadAccount("SpecialSender");check(specialState.bindings[3101000]==210051600 && !specialActive(3101000),"binding and expiry survive relogin");
    reborn::Profile profile;profile.enhancements[0][0][0]=3111000;profile.enhancements[1][4][0]=3418000;std::wstring match=fixture+L"\\enhance.match.ini";
    check(reborn::saveProfile(match,profile),"serialize two-player match enhancement snapshot");reborn::Profile restored;
    check(reborn::loadProfile(match,restored) && restored.enhancements[0][0][0]==3111000 && restored.enhancements[1][4][0]==3418000,"both PvP seats retain weapon and avatar enhancement snapshots");DeleteFileW(match.c_str());
    NativeSpecialState snapshotState;std::set<DWORD> snapshotOwned={210041500,3111000,3111200};DWORD cards[4]={};
    snapshotState.bindings[3111000]=210041500;snapshotState.bindings[3111200]=210041500;snapshotState.bindings[3111300]=210041500;
    specialEnhancementSnapshot(cards,snapshotState,snapshotOwned,210041500,specialNow());
    check(cards[0]==3111000 && cards[1]==3111200 && !cards[2],"match snapshot rejects orphan binding to card not owned");
    snapshotState.expires[3111000]=specialNow()-1;specialEnhancementSnapshot(cards,snapshotState,snapshotOwned,210041500,specialNow());
    check(cards[0]==3111200 && !cards[1],"match snapshot excludes expired card but keeps active card");
    snapshotState.expires[210041500]=specialNow()-1;specialEnhancementSnapshot(cards,snapshotState,snapshotOwned,210041500,specialNow());
    check(!cards[0],"expired target cannot carry active enhancements into match");
    bool complete=true;for(const auto& item:nativeShopItems)if(item.group==3){bool compatible=false;for(const auto& target:nativeShopItems)if(enhanceCompatible(item.id,target.id))compatible=true;complete=complete && compatible;}
    check(complete,"all 80 original enhancement products have a compatible catalog target");
    check(enhanceCompatible(3111800,220146000) && enhanceCompatible(3111800,220256002) && enhanceCompatible(3111800,220156300) && !enhanceCompatible(3111800,220014000),"elemental enhancement recognizes native lighter, pipe and syringe sidearms");
    check(enhanceCompatible(3111700,210082500) && !enhanceCompatible(3111700,220146000) && !enhanceCompatible(3111601,210113000),"fire-rate and ammo-B compatibility match original descriptions");
    specialGrant(110019999,1);avatarId=110019999;specialState.expires[avatarId]=specialNow()-1;
    specialGrant(210051600,1);equippedItems[0]=210051600;specialState.expires[210051600]=specialNow()-1;
    check(specialNormalizeEquipment() && avatarId==150179999 && equippedItems[0]==210041500,"expired clothing and primary weapon fall back to starter loadout");
    accountLease.release();DeleteFileW(senderFile.c_str());DeleteFileW(receiverFile.c_str());RemoveDirectoryW((fixture+L"\\RebornData").c_str());RemoveDirectoryW(fixture.c_str());wcscpy_s(root,savedRoot.c_str());
}
