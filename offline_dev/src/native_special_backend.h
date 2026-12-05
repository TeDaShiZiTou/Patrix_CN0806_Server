#pragma once
#include "native_team_image.h"
static std::wstring specialNotice;
static int specialPopup=0;
static void specialSay(const std::wstring& s){specialNotice=s;}
static bool specialConsume(DWORD id) {
    if(!specialActive(id) || !itemCounts.count(id) || !itemCounts.at(id))return false;
    if(--itemCounts[id]==0){itemCounts.erase(id);ownedItems.erase(id);specialState.expires.erase(id);}return true;
}
static bool specialGrant(DWORD id,DWORD days=0) {
    auto item=nativeShopItem(id);if(!item)return false;
    bool permanent=ownedItems.count(id) && !specialState.expires.count(id);
    if(item->group==4) {
        if(itemCounts[id]>=1000000)return false;
        ++itemCounts[id];
    }
    ownedItems.insert(id);
    if(days && !permanent)specialState.expires[id]=max(specialNow(),specialState.expires[id])+ULONGLONG(days)*86400;
    else if(!days)specialState.expires.erase(id);
    return true;
}
static void specialGoldResponse() {
    BYTE* p=freshCommand(0x7039,0x5002b0);field<DWORD>(p,28)=accountGold;response(p);
}
static void specialInventoryResponse(DWORD id) {
    auto item=nativeShopItem(id);if(!item)return;
    if(!specialActive(id)) {
        BYTE* p=freshCommand(0x7029,0x500240);field<WORD>(p,28)=item->group<=2?WORD(3-item->group):WORD(item->group);field<DWORD>(p,32)=id;response(p);return;
    }
    // The retail update commands insert/copy the same inventory rows as login.
    WORD code=item->group<=2?0x7031:item->group==3?0x7032:0x7036;
    BYTE* p=freshCommand(code,item->group<=2?0x50075c:item->group==3?0x500280:0x500290);BYTE* row=p+28;
    field<BYTE*>(row,0)=va(item->group<=2?0x4f5ef4:item->group==3?0x4f5a78:0x4f5a88);
    field<DWORD>(row,4)=id;
    if(item->group<=2){field<DWORD>(row,8)=100;field<DWORD>(row,12)=id;field<DWORD>(row,32)=specialMinutes(id);}
    else if(item->group==3){field<DWORD>(row,8)=id;field<DWORD>(row,16)=specialMinutes(id);}
    else specialSysInventoryRow(row,id);
    enhanceInventoryRow(row,id);
    response(p);
}
struct NativeSpecialSnapshot {
    DWORD gold=accountGold;std::set<DWORD> owned=ownedItems;std::map<DWORD,DWORD> counts=itemCounts;NativeSpecialState state=specialState;
    void restore()const{accountGold=gold;ownedItems=owned;itemCounts=counts;specialState=state;}
};
#include "native_loot_rules.h"
static bool specialOpen(DWORD id) {
    if(!characterCreated || !specialOpenable(id) || !specialActive(id) || specialState.nextBoxOpen==0xffffffffu)return false;
    NativeSpecialSnapshot before;std::vector<DWORD> grants;DWORD gold=0;
    NativeBoxReceipt receipt;receipt.serial=specialState.nextBoxOpen;receipt.box=id;receipt.time=specialNow();
    auto grant=[&](DWORD product,DWORD days){if(!specialGrant(product,days))return false;grants.push_back(product);return true;};
    if(!specialConsume(id))return false;
    bool ok=true;
    switch(id) {
    case 414013:ok=grant(3111000,3) && grant(3211601,3) && grant(3418000,3);break;
    case 414014:ok=grant(3111100,3) && grant(3211600,3) && grant(3418000,3);break;
    case 414015:ok=grant(3111000,3) && grant(3111100,3) && grant(3418000,3);break;
    case 414018:ok=grant(211141207,7) && grant(220024100,30) && grant(230024700,30) && grant(240145100,30);break;
    case 414006:gold=1000;break;case 414007:gold=5000;break;case 414008:gold=10000;break;case 414009:gold=100000;break;
    case 414040:gold=500;break;case 414041:gold=1000;break;case 414042:gold=5000;break;case 414043:gold=10000;break;
    default: {
        std::vector<NativeLootReward> rewards;DWORD total=0,roll=0;
        if(!lootRewards(id,rewards,total) || !lootRoll(total,roll)){ok=false;break;}
        const auto* reward=lootSelect(rewards,roll);if(!reward){ok=false;break;}
        gold=reward->gold;
        if(reward->item) {
            auto item=nativeShopItem(reward->item);
            if(!item){ok=false;break;}
            if(item->group!=4 && specialActive(reward->item) && !specialState.expires.count(reward->item) && reward->duplicateGold)gold+=reward->duplicateGold;
            else {
                DWORD count=itemCounts.count(reward->item)?itemCounts.at(reward->item):0;
                if(item->group==4 && (reward->quantity==0 || reward->quantity>1000000 || count>1000000-reward->quantity)){ok=false;break;}
                ok=grant(reward->item,reward->days);
                if(ok && item->group==4)itemCounts[reward->item]+=reward->quantity-1;
                if(ok){receipt.item=reward->item;receipt.days=reward->days;receipt.quantity=reward->quantity;}
            }
        }
        break;
    }}
    if(ULONGLONG(accountGold)+gold>0x7fffffffULL)ok=false;
    if(ok){accountGold+=gold;receipt.gold=gold;specialState.boxHistory.push_back(receipt);++specialState.nextBoxOpen;
        if(specialState.boxHistory.size()>64)specialState.boxHistory.erase(specialState.boxHistory.begin());}
    if(!ok || !saveAccount()){before.restore();specialSay(L"道具使用未完成，物品和余额已保留。");return false;}
    specialInventoryResponse(id);for(DWORD product:grants)specialInventoryResponse(product);specialGoldResponse();
    auto boxInfo=nativeShopItem(id);
    std::wstring notice=std::wstring(boxInfo?boxInfo->name:L"宝箱")+L"已开启";
    if(gold)notice+=L"，获得 "+std::to_wstring(gold)+L" G";
    for(DWORD product:grants){auto prodInfo=nativeShopItem(product);notice+=L"\n"+std::wstring(prodInfo?prodInfo->name:L"物品")+(receipt.item==product?L" x"+std::to_wstring(receipt.quantity)+(receipt.days?L" ("+std::to_wstring(receipt.days)+L"天)":L""):L"");}
    specialSay(notice);
    if(logFile){fprintf(logFile,"SPECIAL open id=%lu gold=%lu rewards=%u serial=%lu rules=offline committed=1\n",id,gold,(unsigned)grants.size(),receipt.serial);fflush(logFile);}return true;
}
static bool specialFindAccount(DWORD id,const std::string& name,NativeAccountRecord& found) {
    int count=0;
    for(const auto& r:specialAccounts())if((id && r.id==id && (name.empty() || name==r.name)) || (!id && !name.empty() && name==r.name)){found=r;++count;}
    return count==1;
}
static bool specialAccountOnline(const NativeAccountRecord& r) {
    HANDLE file=CreateFileW((r.path+L".session.lock").c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(file!=INVALID_HANDLE_VALUE){CloseHandle(file);return false;}
    return GetLastError()==ERROR_SHARING_VIOLATION;
}
static bool specialMutualPartner(const NativeAccountRecord& r) {
    return specialState.partner==r.id && r.special.partner==localUserId &&
        specialState.partnerKind==r.special.partnerKind && specialState.friends.count(r.id) &&
        r.special.friends.count(localUserId) && !specialState.blacklist.count(r.id) && !r.special.blacklist.count(localUserId);
}
static DWORD specialBuddyRelation(const NativeAccountRecord& r) {
    return specialMutualPartner(r)?specialState.partnerKind:3;
}
static void specialBuddyRow(BYTE* row,const NativeAccountRecord& r,DWORD relation=3,DWORD affection=0) {
    field<BYTE*>(row,0)=va(0x4fc0d0);field<DWORD>(row,4)=r.id;text(row+8,r.name);field<WORD>(row,36)=r.sex;field<DWORD>(row,40)=r.avatar;
    bool online=specialAccountOnline(r);field<BYTE>(row,44)=online?1:0;field<DWORD>(row,48)=online?1:0;
    field<DWORD>(row,52)=nativeAccountLevel(r.experience);field<DWORD>(row,60)=affection;field<DWORD>(row,64)=relation;
}
static NativeAccountRecord specialLanAccount(const reborn::lan::BuddyPeer& value) {
    const auto& peer=value.peer;NativeAccountRecord r;
    r.id=peer.id;r.name=peer.name;r.sex=(WORD)peer.sex;r.avatar=peer.avatar;r.experience=peer.experience;
    if(value.followsYou)r.special.friends[localUserId]=3;
    if(value.blockedYou)r.special.blacklist.insert(localUserId);
    if(value.partnerKind){r.special.partner=localUserId;r.special.partnerKind=value.partnerKind;}
    return r;
}
static bool specialSocialAccount(DWORD id,NativeAccountRecord& r,reborn::lan::BuddyPeer* remote=nullptr) {
    if(remote)*remote={};
    if(reborn::lan::configured()){
#ifdef REBORN_PAGE_QA
        bool enabled=GetEnvironmentVariableA("REBORN_PAGE_QA_FRIENDS_BASELINE",nullptr,0)==0;
#else
        bool enabled=true;
#endif
        if(enabled){
            std::vector<reborn::lan::BuddyPeer> peers;
            if(lanBuddyDirectory(peers))for(const auto& peer:peers)if(peer.peer.id==id){r=specialLanAccount(peer);if(remote)*remote=peer;return true;}
            auto cached=specialState.lanFriendPeers.find(id);
            if(cached!=specialState.lanFriendPeers.end()){r=specialLanAccount(cached->second);if(remote)*remote=cached->second;return true;}
            auto blocked=specialState.lanBlockedPeers.find(id);
            if(blocked!=specialState.lanBlockedPeers.end()){
                reborn::lan::BuddyPeer peer={};peer.peer=blocked->second;r=specialLanAccount(peer);if(remote)*remote=peer;return true;
            }
        }
    }
    return specialFindAccount(id,{},r);
}
static void specialBuddyList() {
    if(!field<BYTE*>(va(0x532b70),0))return;
    BYTE* p=freshCommand(0x7042,0x500934);((void (__thiscall*)(void*))va(0x4b2dc0))(p);
    std::set<DWORD> listed;
    auto append=[&](const NativeAccountRecord& r,bool blocked,int online=-1){
        if(!listed.insert(r.id).second)return;
        auto affection=specialState.affection.find(r.id);
        BYTE row[68]={};specialBuddyRow(row,r,specialBuddyRelation(r),affection==specialState.affection.end()?0:affection->second);
        if(online>=0){field<BYTE>(row,44)=online?1:0;field<DWORD>(row,48)=online?1:0;}
        DWORD id=r.id;BYTE* entry=((BYTE* (__thiscall*)(void*,DWORD*))va(0x428fa0))(p+(blocked?40:28),&id);
        ((void (__thiscall*)(void*,void*))va(0x4253c0))(entry,row);HeapFree(GetProcessHeap(),0,field<void*>(row+8,4));
    };
    bool lan=reborn::lan::configured();
    for(const auto& r:specialAccounts()){
        bool blocked=specialState.blacklist.count(r.id)!=0;
        if(!blocked && !specialState.friends.count(r.id))continue;
        if(lan && (specialState.lanFriendPeers.count(r.id) || specialState.lanBlockedPeers.count(r.id)))continue;
        append(r,blocked);
    }
    if(lan){
        std::vector<reborn::lan::BuddyPeer> online;lanBuddyDirectory(online);
        for(const auto& entry:specialState.lanFriendPeers){
            if(!specialState.friends.count(entry.first) || specialState.blacklist.count(entry.first))continue;
            auto value=entry.second;bool connected=false;
            for(const auto& peer:online)if(peer.peer.id==entry.first){value=peer;connected=true;break;}
            append(specialLanAccount(value),false,connected?1:0);
        }
        for(const auto& entry:specialState.lanBlockedPeers){
            if(!specialState.blacklist.count(entry.first))continue;
            reborn::lan::BuddyPeer value={};value.peer=entry.second;bool connected=false;
            for(const auto& peer:online)if(peer.peer.id==entry.first){value=peer;connected=true;break;}
            append(specialLanAccount(value),true,connected?1:0);
        }
    }
    response(p);
}
static bool specialFriend(DWORD id) {
    NativeAccountRecord r;reborn::lan::BuddyPeer remote={};
    if(!characterCreated || !id || id==localUserId || !specialSocialAccount(id,r,&remote))return false;
    if(specialState.blacklist.count(id) || r.special.blacklist.count(localUserId) ||
       (specialState.friends.size()>=512 && !specialState.friends.count(id)))return false;
    auto before=specialState;specialState.friends[id]=3;if(remote.peer.id)specialState.lanFriendPeers[id]=remote;
    if(!saveAccount()){specialState=before;return false;}
    if(reborn::lan::configured())syncLanChatProfile();
#if !defined(REBORN_CONSOLE_TRANSACTION_TEST)
    specialBuddyList();
#endif
    return true;
}
static bool specialRemoveFriend(DWORD id,bool block=false) {
    NativeAccountRecord r;reborn::lan::BuddyPeer remote={};
    if(!characterCreated || !id || id==localUserId || (block && specialState.blacklist.size()>=512 && !specialState.blacklist.count(id)) ||
       !specialSocialAccount(id,r,&remote))return false;
    auto before=specialState;specialState.friends.erase(id);specialState.affection.erase(id);specialState.lanFriendPeers.erase(id);
    if(specialState.partner==id)specialState.partner=0;
    if(block){specialState.blacklist.insert(id);if(remote.peer.id)specialState.lanBlockedPeers[id]=remote.peer;}
    if(!saveAccount()){specialState=before;return false;}
    if(reborn::lan::configured())syncLanChatProfile();specialBuddyList();return true;
}
static bool specialUnblock(DWORD id) {
    if(!characterCreated || !specialState.blacklist.count(id))return false;
    auto before=specialState;specialState.blacklist.erase(id);specialState.lanBlockedPeers.erase(id);
    if(!saveAccount()){specialState=before;return false;}
    if(reborn::lan::configured())syncLanChatProfile();specialBuddyList();return true;
}
static bool specialChoosePartner(DWORD id,DWORD kind) {
    NativeAccountRecord r;reborn::lan::BuddyPeer remote={};
    if(!characterCreated || id==localUserId || (kind!=1 && kind!=2) || !specialSocialAccount(id,r,&remote) ||
       !specialState.friends.count(id) || !r.special.friends.count(localUserId) ||
       specialState.blacklist.count(id) || r.special.blacklist.count(localUserId))return false;
    auto before=specialState;specialState.partner=id;specialState.partnerKind=kind;
    if(remote.peer.id)specialState.lanFriendPeers[id]=remote;
    if(!saveAccount()){specialState=before;return false;}
    if(reborn::lan::configured())syncLanChatProfile();
#if !defined(REBORN_CONSOLE_TRANSACTION_TEST)
    specialBuddyList();
#endif
    specialSay(specialMutualPartner(r)?L"双方密友关系已确认。":L"已选择密友，等待对方选择相同关系。");return true;
}
static bool specialClearPartner(DWORD id) {
    if(!characterCreated || specialState.partner!=id)return false;
    auto before=specialState;specialState.partner=0;
    if(!saveAccount()){specialState=before;return false;}
    if(reborn::lan::configured())syncLanChatProfile();specialBuddyList();return true;
}
static bool specialRefreshLanFriendPeerDirectory(const std::vector<reborn::lan::BuddyPeer>& online) {
    bool changed=false;
    for(const auto& peer:online)if(peer.peer.id && specialState.friends.count(peer.peer.id) && !specialState.blacklist.count(peer.peer.id)) {
        auto cached=specialState.lanFriendPeers.find(peer.peer.id);
        if(cached==specialState.lanFriendPeers.end() || memcmp(&cached->second,&peer,sizeof(peer))) {
            specialState.lanFriendPeers[peer.peer.id]=peer;changed=true;
        }
    }
    return changed;
}
static void specialSocialTick() {
    static ULONGLONG last=0;ULONGLONG now=GetTickCount64();if(now-last<2000 || !characterCreated || matchRunning)return;last=now;
    reborn::StoreGate gate(root);if(!gate)return;
    std::string snapshot=std::to_string(localUserId);
    auto accounts=specialAccounts();
    for(const auto& r:accounts)if((specialState.friends.count(r.id) || specialState.blacklist.count(r.id)) &&
        !(reborn::lan::configured() && (specialState.lanFriendPeers.count(r.id) || specialState.lanBlockedPeers.count(r.id))))
        snapshot+=":"+std::to_string(r.id)+":"+std::to_string(specialBuddyRelation(r))+":"+
            std::to_string(r.special.friends.count(localUserId))+":"+std::to_string(specialAccountOnline(r))+":"+
            std::to_string(specialState.blacklist.count(r.id))+":"+std::to_string(specialState.affection[r.id])+":"+
            std::to_string(r.avatar)+":"+std::to_string(nativeAccountLevel(r.experience))+":"+r.name;
    bool externalFriend=false;
    if(reborn::lan::configured())for(const auto& entry:specialState.friends)
        if(!std::any_of(accounts.begin(),accounts.end(),[&](const auto& account){return account.id==entry.first;})) {externalFriend=true;break;}
    if(reborn::lan::configured() && (externalFriend || !specialState.lanFriendPeers.empty() || !specialState.lanBlockedPeers.empty())){
        std::vector<reborn::lan::BuddyPeer> online;bool directoryReady=lanBuddyDirectory(online);
        auto before=specialState;bool changed=directoryReady && specialRefreshLanFriendPeerDirectory(online);
        for(auto& entry:specialState.lanFriendPeers){
            bool connected=false;
            for(const auto& peer:online)if(peer.peer.id==entry.first){
                connected=true;if(memcmp(&entry.second,&peer,sizeof(peer))){entry.second=peer;changed=true;}
                if(specialState.partner==entry.first && (!peer.followsYou || peer.blockedYou)){specialState.partner=0;changed=true;}
                break;
            }
            auto r=specialLanAccount(entry.second);const auto& peer=entry.second.peer;
            snapshot+=":friend:"+std::to_string(peer.id)+":"+std::to_string(connected)+":"+std::to_string(specialBuddyRelation(r))+":"+
                std::to_string(entry.second.followsYou)+":"+std::to_string(entry.second.blockedYou)+":"+std::to_string(entry.second.partnerKind)+":"+
                std::to_string(peer.avatar)+":"+std::to_string(peer.experience)+":"+std::to_string(peer.sex)+":"+peer.name;
        }
        for(auto& entry:specialState.lanBlockedPeers){
            bool connected=false;
            for(const auto& value:online)if(value.peer.id==entry.first){
                connected=true;if(memcmp(&entry.second,&value.peer,sizeof(value.peer))){entry.second=value.peer;changed=true;}break;
            }
            const auto& peer=entry.second;
            snapshot+=":blocked:"+std::to_string(peer.id)+":"+std::to_string(connected)+":"+std::to_string(peer.avatar)+":"+std::to_string(peer.experience)+":"+std::to_string(peer.sex)+":"+peer.name;
        }
        if(changed){if(!saveAccount())specialState=before;else syncLanChatProfile();}
    }
    static std::string previous;if(snapshot!=previous){
        const bool changed=!previous.empty();previous=snapshot;specialBuddyList();
        if(changed)InterlockedExchange(&achievementProgressPending,1);
    }
}
#include "native_lan_mail.h"
static void specialSendGift(BYTE* cmd) {
    WORD group=field<WORD>(cmd,28);DWORD id=field<DWORD>(cmd,32),target=field<DWORD>(cmd,36);
    auto item=nativeShopItem(id);NativeAccountRecord recipient;
    std::string name=readText(cmd+40),message=readText(cmd+68);
    bool ok=characterCreated && item && group==(item->group<=2?3-item->group:item->group) && target!=localUserId && message.size()<=200 && message.find('\0')==std::string::npos && nativeLanMailRecipient(target,name,recipient) && recipient.id!=localUserId && specialState.outbox.size()<4096 && specialState.nextGift<0xffffffffu;
    DWORD affection=specialAffection(id);
    if(ok)ok=!specialState.blacklist.count(recipient.id) && !recipient.special.blacklist.count(localUserId);
    if(ok && affection)ok=specialMutualPartner(recipient);
    NativeSpecialSnapshot before;
    if(ok && accountGold<item->goldPrice)ok=false;
    reborn::lan::MailEnvelope envelope={};bool network=nativeLanMailEnabled(),delivered=false;
    if(ok && network){envelope=nativeLanEnvelope(recipient.id,recipient.name,1,specialState.nextGift,"Gift",message,id,affection);ok=nativeLanMailRequest(reborn::lan::MailReserve,envelope);}
    if(ok) {
        NativeGift g;g.serial=specialState.nextGift++;g.to=recipient.id;g.item=id;g.recipient=recipient.name;g.message=message;g.affection=affection;
        specialState.outbox.push_back(g);accountGold-=item->goldPrice;
        if(network){specialState.lanRoutes.insert(nativeLanRoute(1,g.serial));specialState.lanOutbox.push_back(envelope);}
        recordGoldSpend(item->goldPrice);
        if(affection)specialState.affection[recipient.id]=(DWORD)min(1000000ULL,ULONGLONG(specialState.affection[recipient.id])+affection);
        if(!saveAccount()){before.restore();ok=false;}else if(network)delivered=nativeLanMailRequest(reborn::lan::MailCommit,envelope);
    }
    BYTE* p=freshCommand(ok?0x7028:0x7027,ok?0x500220:0x500210);field<DWORD>(p,28)=ok?accountGold:1;response(p);
    if(ok){specialGoldResponse();specialSay(network && !delivered?L"礼物和扣款已保存，正在等待房主确认投递。重新登录后会继续投递，不会再次扣款。":L"礼物已送达对方的原生礼品箱。对方离线也可在下次登录后领取。");}
    else specialSay(affection?L"赠送未完成：好感度礼物仅能赠给双方已确认的密友，请同时检查余额。":L"赠送未完成：请检查角色名、余额；不能赠送给自己或重名角色。");
    if(logFile){fprintf(logFile,"SPECIAL gift item=%lu target=%lu ok=%d gold=%lu\n",id,recipient.id,ok,accountGold);fflush(logFile);}
}
struct NativeIncomingGift {DWORD mail=0,from=0;std::string sender;NativeGift gift;std::wstring receipt;ULONGLONG time=0;};
static std::vector<NativeIncomingGift> specialIncoming(bool includeClosed=false,const std::vector<NativeAccountRecord>* snapshot=nullptr) {
    std::vector<NativeIncomingGift> result;std::set<DWORD> ids;
    auto loaded=snapshot?std::vector<NativeAccountRecord>():specialAccounts(true);
    const auto& accounts=snapshot?*snapshot:loaded;
    for(const auto& incoming:specialState.lanInbox)ids.insert(incoming.id);
    // Persisted plain-mail IDs, including deletion tombstones, cannot become
    // attachment IDs when a gift is added later.
    for(const auto& r:accounts)for(const auto& mail:r.special.sentMail)if(mail.to==localUserId && !r.special.lanRoutes.count(nativeLanRoute(0,mail.serial)))ids.insert(mail.id);
    for(const auto& r:accounts)for(const auto& g:r.special.outbox) {
        if(g.to!=localUserId || r.special.lanRoutes.count(nativeLanRoute(1,g.serial)))continue;
        NativeIncomingGift v;v.from=r.id;v.sender=r.name;v.gift=g;v.receipt=std::to_wstring(r.id)+L"_"+std::to_wstring(g.serial);
        v.mail=(r.id*16777619u)^g.serial;if(!v.mail)v.mail=1;
        // Reserve closed gifts too: deleting/claiming an earlier collision must
        // not change another visible gift's ID during a native clear loop.
        while(!ids.insert(v.mail).second){if(++v.mail==0)v.mail=1;}
        if(!includeClosed && (specialState.receipts.count(v.receipt) || specialState.deletedGifts.count(v.receipt)))continue;
        result.push_back(v);
    }
    for(const auto& entry:specialState.lanInbox){const auto& m=entry.mail;if(!m.kind || m.to!=localUserId)continue;
        NativeIncomingGift v;v.mail=entry.id;v.from=m.from;v.sender=m.sender;v.receipt=nativeLanReceipt(m);v.time=m.time;
        v.gift.serial=m.serial;v.gift.to=m.to;v.gift.item=m.item;v.gift.affection=m.affection;v.gift.recipient=m.recipient;v.gift.message=m.body;
        if(!includeClosed && (specialState.receipts.count(v.receipt) || specialState.deletedGifts.count(v.receipt)))continue;result.push_back(v);}
    return result;
}
#include "native_mail_backend.h"
static bool specialClaim(DWORD mail) {
    if(!characterCreated || specialState.receipts.size()>=2000)return false;
    for(const auto& g:specialIncoming())if(g.mail==mail) {
        NativeSpecialSnapshot before;
        if(!specialGrant(g.gift.item)){before.restore();return false;}
        specialState.receipts.insert(g.receipt);
        NativeAccountRecord sender;
        if(g.gift.affection && specialSocialAccount(g.from,sender) && specialMutualPartner(sender))
            specialState.affection[g.from]=(DWORD)min(1000000ULL,ULONGLONG(specialState.affection[g.from])+g.gift.affection);
        if(!saveAccount()){before.restore();return false;}
        auto claimInfo=nativeShopItem(g.gift.item);
        specialInventoryResponse(g.gift.item);specialMailList();specialSay(L"礼物已领取入库："+std::wstring(claimInfo?claimInfo->name:L"物品"));
        if(logFile){fprintf(logFile,"SPECIAL claim mail=%lu from=%lu item=%lu committed=1\n",mail,g.from,g.gift.item);fflush(logFile);}return true;
    }return false;
}
#include "native_team_rules.h"
static void specialTeamBase(BYTE* row,const NativeAccountRecord& owner,DWORD points=0) {
    field<BYTE*>(row,0)=va(0x4fc22c);field<DWORD>(row,4)=owner.special.team;field<DWORD>(row,8)=0;field<DWORD>(row,12)=owner.special.iconHash;text(row+16,owner.special.teamName);
    field<DWORD>(row,8)=specialTeamLevel(points);
}
#include "native_lan_team.h"
static BYTE* specialTeamRank(int requested,DWORD ownTeam,DWORD requestedCount,DWORD kind) {
    if(reborn::lan::configured())return nativeLanTeamRank(requested,ownTeam,requestedCount,kind);
    auto accounts=specialAccounts();std::vector<NativeAccountRecord> teams;
    for(const auto& r:accounts)if(r.special.team && r.special.teamOwner==r.id)teams.push_back(r);
    std::map<DWORD,DWORD> members;
    auto totals=specialTeamTotals(accounts);
    for(const auto& r:accounts){DWORD team=specialEffectiveTeam(r,accounts);if(team)++members[team];}
    kind=min(4u,kind);
    std::sort(teams.begin(),teams.end(),[&](const auto& a,const auto& b){
        const auto& x=totals[a.special.team];const auto& y=totals[b.special.team];
        if(kind==0){int order=_stricmp(a.special.teamName.c_str(),b.special.teamName.c_str());if(order)return order<0;}
        if(kind==1 && x.points!=y.points)return x.points>y.points;
        if(kind==2){ULONGLONG left=ULONGLONG(x.wins)*max(1u,y.wins+y.losses),right=ULONGLONG(y.wins)*max(1u,x.wins+x.losses);if(left!=right)return left>right;}
        if(kind==3 && members[a.special.team]!=members[b.special.team])return members[a.special.team]>members[b.special.team];
        if(kind==4){DWORD left=specialTeamLevel(x.points),right=specialTeamLevel(y.points);if(left!=right)return left>right;}
        return a.special.team<b.special.team;
    });
    DWORD limit=min(10u,max(1u,requestedCount)),offset=requested<0?0u:(DWORD)requested;
    if(requested==-1 && ownTeam)for(size_t i=0;i<teams.size();++i)if(teams[i].special.team==ownTeam){offset=(DWORD)i/limit*limit;break;}
    DWORD last=teams.empty()?0:(DWORD)teams.size()-1;offset=min(offset,last);
    DWORD count=min(limit,(DWORD)teams.size()-offset);
    BYTE* p=freshCommand(0x7074,0x500844);field<DWORD>(p,28)=(DWORD)teams.size();field<DWORD>(p,32)=kind<=4?kind:4;
    BYTE* rows=allocate(max(1u,count)*64);
    for(DWORD i=0;i<count;++i){BYTE* row=rows+i*64;DWORD team=teams[offset+i].special.team;const auto& stats=totals[team];specialTeamBase(row,teams[offset+i],stats.points);field<BYTE*>(row,0)=va(0x4fc23c);field<DWORD>(row,44)=stats.wins;field<DWORD>(row,48)=stats.losses;field<DWORD>(row,52)=members[team];field<DWORD>(row,56)=stats.points;field<DWORD>(row,60)=offset+i+1;}
    vector(p+36,rows,count,64);response(p);
    if(logFile){fprintf(logFile,"TEAM rank offset=%lu count=%lu total=%u kind=%lu\n",offset,count,(unsigned)teams.size(),field<DWORD>(p,32));fflush(logFile);}
    return p;
}
static BYTE* specialTeamDetail(DWORD id) {
    if(reborn::lan::configured()){nativeLanTeamSync(false,true);return nativeLanTeamDetail(id);}
    if(!id || id!=specialState.team)return nullptr;
    auto accounts=specialAccounts();
    auto totals=specialTeamTotals(accounts);
    for(const auto& owner:accounts)if(owner.special.team==id && owner.special.teamOwner==owner.id) {
        const auto& stats=totals[id];BYTE* p=freshCommand(0x70a4,0x500864);BYTE* row=p+28;specialTeamBase(row,owner,stats.points);field<BYTE*>(row,0)=va(0x4fc314);text(row+64,owner.special.teamMessage);specialBuddyRow(row+92,owner,2);
        field<DWORD>(row,48)=stats.wins;field<DWORD>(row,52)=stats.losses;field<DWORD>(row,56)=stats.points;
        unsigned total=1;
        for(int group=0;group<2;++group) {
            std::vector<NativeAccountRecord> members;
            for(const auto& r:accounts)if(r.id!=owner.id && specialEffectiveTeam(r,accounts)==id && (owner.special.teamOfficers.count(r.id)!=0)==(group==0))members.push_back(r);
            BYTE* list=allocate(max(size_t(1),members.size())*68);for(size_t i=0;i<members.size();++i)specialBuddyRow(list+68*i,members[i],group==0?1:0);
            vector(row+160+group*16,list,(DWORD)members.size(),68);total+=(unsigned)members.size();
        }
        field<DWORD>(row,44)=total;response(p);return p;
    }
    return nullptr;
}
static bool specialCreateTeam(const std::string& name) {
    if(reborn::lan::configured()){
        if(name.size()<3 || name.size()>16 || name.find_first_of("\r\n=|")!=name.npos || name.find('\0')!=name.npos)return false;
        reborn::lan::TeamRequest q={};q.action=reborn::lan::TeamCreateReserve;memcpy(q.name,name.data(),name.size());return nativeLanTeamPaidMutation(q,414011);
    }
    reborn::StoreGate gate(root);if(!gate)return false;specialRefreshTeam();
    if(!characterCreated || specialState.team || name.size()<3 || name.size()>16 || name.find_first_of("\r\n=|")!=name.npos || !specialActive(414011))return false;
    auto accounts=specialAccounts();std::set<DWORD> used;
    for(const auto& r:accounts)for(const auto& entry:r.special.combat.teams)used.insert(entry.first);
    for(const auto& r:accounts)if(r.special.team && r.special.teamOwner==r.id) {
        if(!_stricmp(r.special.teamName.c_str(),name.c_str()))return false;
        used.insert(r.special.team);
    }
    DWORD team=localUserId;
    while(used.count(team)){if(team==0x7fffffffu)team=1;else ++team;if(team==localUserId)return false;}
    NativeSpecialSnapshot before;if(!specialConsume(414011))return false;
    specialState.team=team;specialState.teamOwner=localUserId;specialState.teamName=name;
    if(!saveAccount()){before.restore();return false;}
    NativeAccountRecord owner;owner.id=localUserId;owner.name=characterName;owner.avatar=avatarId;owner.sex=characterSex;owner.special=specialState;
    specialInventoryResponse(414011);BYTE* p=freshCommand(0x7092,0x5003d0);specialTeamBase(p+28,owner);response(p);
    if(logFile){fprintf(logFile,"SPECIAL team created=%lu name=%s badgeConsumed=1\n",localUserId,name.c_str());fflush(logFile);}return true;
}
static bool specialUpdateIcon(DWORD team,DWORD,std::string bytes) {
    if(!characterCreated || !team || specialState.team!=team || specialState.teamOwner!=localUserId || !specialActive(414012) || !specialValidImage(bytes))return false;
    DWORD hash=0;if(!specialCompatibleIcon(bytes,hash))return false;
    if(reborn::lan::configured()){
        reborn::lan::TeamRequest q={};q.action=reborn::lan::TeamIconReserve;q.team=team;q.iconSize=(DWORD)bytes.size();q.iconHash=hash;
        memcpy(q.icon,bytes.data(),bytes.size());return nativeLanTeamPaidMutation(q,414012);
    }
    NativeSpecialSnapshot before;if(!specialConsume(414012))return false;
    specialState.teamIcon=bytes;specialState.iconHash=hash;
    if(!saveAccount()){before.restore();return false;}
    specialInventoryResponse(414012);
    BYTE* p=freshCommand(0x70a6,0x4ff154);field<DWORD>(p,28)=team;field<DWORD>(p,32)=specialState.iconHash;text(p+36,bytes);response(p);
    specialSay(L"战队徽章已更新。");return true;
}
static void specialUse(DWORD id) {
    if(!characterCreated || !specialActive(id)){specialSay(L"道具不存在、已耗尽或已过期。");return;}
    if(specialOpenable(id)){specialOpen(id);return;}
    if(id==414011){if(specialState.team)specialSay(L"已有战队，创建徽章未消耗。");else specialPopup=42;return;}
    if(id==414012){if(specialState.team && specialState.teamOwner==localUserId)specialPopup=45;else specialSay(L"只有战队队长可以使用战队标志修改徽章。");return;}
    if(specialAffection(id)){specialSay(L"好感度礼物请在商城赠送给双方已确认的密友。");return;}
    specialSay(L"此道具持有即生效，无需消耗使用。");
}
static bool specialEnhance(DWORD target,DWORD improve) {
    if(!characterCreated || !specialActive(target) || !specialActive(improve) || !enhanceCompatible(improve,target))return false;
    NativeSpecialSnapshot before;DWORD oldTarget=specialState.bindings.count(improve)?specialState.bindings[improve]:0;
    std::vector<DWORD> replaced;unsigned used=0;
    for(const auto& b:specialState.bindings)if(b.second==target && b.first!=improve && specialActive(b.first)) {
        if(enhanceEffect(b.first)==enhanceEffect(improve))replaced.push_back(b.first);else ++used;
    }
    if(used>=4)return false;
    for(DWORD id:replaced)specialState.bindings.erase(id);specialState.bindings[improve]=target;
    if(!saveAccount()){before.restore();return false;}
    if(oldTarget && oldTarget!=target)specialInventoryResponse(oldTarget);
    for(DWORD id:replaced)specialInventoryResponse(id);
    specialInventoryResponse(target);specialInventoryResponse(improve);
    auto targetInfo=nativeShopItem(target),improveInfo=nativeShopItem(improve);
    specialSay(L"强化已绑定："+std::wstring(targetInfo?targetInfo->name:L"装备")+L"\n"+std::wstring(improveInfo?improveInfo->name:L"强化道具"));
    if(logFile){fprintf(logFile,"ENHANCE target=%lu improve=%lu replaced=%u committed=1\n",target,improve,(unsigned)replaced.size());fflush(logFile);}return true;
}
static void specialExpiryTick() {
    static ULONGLONG last=0;ULONGLONG tick=GetTickCount64();if(tick-last<2000 || !characterCreated || matchRunning)return;last=tick;
    reborn::StoreGate gate(root);if(!gate)return;
    DWORD beforeAvatar=avatarId,beforeEquipment[6];memcpy(beforeEquipment,equippedItems,sizeof(beforeEquipment));
    if(specialNormalizeEquipment()) {
        if(!saveAccount()){avatarId=beforeAvatar;memcpy(equippedItems,beforeEquipment,sizeof(beforeEquipment));return;}
        BYTE* reply=freshCommand(0x7054,0x500360);text(reply+28,equipmentText());response(reply);
        if(BYTE* profile=field<BYTE*>(va(0x539670),0))field<DWORD>(profile,40)=avatarId;
        if(sharedRoomId && lockLobby()){if(auto room=findRoom(sharedRoomId)){room->members[sharedSeat]=localMember();++room->generation;}sharedLobby.unlock();}
    }
    static std::set<std::wstring> removed;
    for(const auto& entry:specialState.expires)if(ownedItems.count(entry.first) && entry.second<=specialNow()) {
        auto key=std::to_wstring(localUserId)+L":"+std::to_wstring(entry.first)+L":"+std::to_wstring(entry.second);
        if(!removed.insert(key).second)continue;
        specialInventoryResponse(entry.first);
        auto binding=specialState.bindings.find(entry.first);if(binding!=specialState.bindings.end())specialInventoryResponse(binding->second);
    }
}
