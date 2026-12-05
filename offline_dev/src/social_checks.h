#pragma once
static void testLanFriendPeerPersistence() {
    auto path=reborn::rootPath()+L"\\lan-friend-checks-"+std::to_wstring(GetCurrentProcessId())+L".ini";
    NativeSpecialState fixture;fixture.friends[17]=3;fixture.partner=17;fixture.partnerKind=2;fixture.team=99;
    reborn::lan::BuddyPeer peer={};peer.peer.id=17;peer.peer.avatar=77;peer.peer.experience=12345;peer.peer.sex=2;
    auto name=ansi(L"远端密友");strncpy_s(peer.peer.name,name.c_str(),_TRUNCATE);peer.followsYou=1;peer.partnerKind=2;
    fixture.lanFriendPeers[17]=peer;
    check(reborn::atomicText(path,serializeSpecialState(fixture)),"write remote friend metadata");
    auto loaded=readSpecialState(path);
    check(loaded.lanFriendPeers.size()==1 && !memcmp(&loaded.lanFriendPeers.at(17),&peer,sizeof(peer)),"remote mutual choice and GBK public profile persist exactly");
    check(loaded.partner==17 && loaded.partnerKind==2 && loaded.team==99 && loaded.friends==fixture.friends,"friend metadata preserves account relationship and team");
    fixture.friends.clear();check(reborn::atomicText(path,serializeSpecialState(fixture)),"write removed remote friend fixture");
    check(readSpecialState(path).lanFriendPeers.empty(),"deleted friends have no orphan metadata");
    std::wstring invalid=L"[Special]\r\nFriends=17:3:0,18:3:0,\r\nLanFriendPeers=17:77:12345:2:1:0:2:"+specialHex(name)+
        L",18:77:0:2:2:0:0:61,18:77:0:2:0:1:2:61,18:77:0:2:0:0:2:61,18:77:0:65536:1:0:1:61,18:77:0:2:1:0:3:61,18:77:0:2:1:0:1:610062,19:77:0:2:1:0:1:61,-18:77:0:2:1:0:1:61,18x:77:0:2:1:0:1:61,18:4294967296:0:2:1:0:1:61,\r\n";
    check(reborn::atomicText(path,invalid),"write malformed remote friend metadata");loaded=readSpecialState(path);
    check(loaded.lanFriendPeers.size()==1 && loaded.lanFriendPeers.count(17),"reject invalid flags, names, orphan IDs and numeric overflow");
    fixture={};std::wstring rows,friends;
    for(DWORD id=1;id<=513;++id){friends+=std::to_wstring(id)+L":3:0,";rows+=std::to_wstring(id)+L":77:10:2:1:0:1:"+specialHex(std::string(63,'a'))+L",";}
    check(rows.size()>65536 && reborn::atomicText(path,L"[Special]\r\nFriends="+friends+L"\r\nLanFriendPeers="+rows+L"\r\n"),"write remote friend metadata beyond Windows profile line capacity");
    loaded=readSpecialState(path);check(loaded.lanFriendPeers.size()==512 && loaded.lanFriendPeers.count(512) && !loaded.lanFriendPeers.count(513),"complete account read retains 512 bounded remote friend profiles");
    check(DeleteFileW(path.c_str())!=0,"remove isolated remote friend fixture");
}
static void testLanBlockedPeerPersistence() {
    auto path=reborn::rootPath()+L"\\lan-blocked-checks-"+std::to_wstring(GetCurrentProcessId())+L".ini";
    NativeSpecialState fixture;fixture.team=19;fixture.teamName="PreservedTeam";fixture.friends[99]=3;
    reborn::lan::ChatPeer peer={};peer.id=17;peer.avatar=77;peer.experience=12345;peer.sex=2;
    auto name=ansi(L"跨目录角色");strncpy_s(peer.name,name.c_str(),_TRUNCATE);
    fixture.blacklist.insert(peer.id);fixture.lanBlockedPeers[peer.id]=peer;
    check(reborn::atomicText(path,serializeSpecialState(fixture)),"write remote blacklist account metadata");
    auto loaded=readSpecialState(path);
    check(loaded.lanBlockedPeers.size()==1 && !memcmp(&loaded.lanBlockedPeers[17],&peer,sizeof(peer)),"remote public profile and GBK name persist exactly");
    check(loaded.team==19 && loaded.teamName==fixture.teamName && loaded.friends==fixture.friends,"remote profile persistence preserves other social state");
    fixture.blacklist.clear();check(reborn::atomicText(path,serializeSpecialState(fixture)),"write removed remote blacklist metadata");
    check(readSpecialState(path).lanBlockedPeers.empty(),"serialization excludes profiles no longer blacklisted");
    std::wstring malformed=L"[Special]\r\nBlacklist=17,18,\r\nLanBlockedPeers=17:77:12345:2:"+specialHex(name)+L",18:77:12345:2:610062,18:77:12345:2:0g,18:77:12345:2:1,18:77:12345:65536:61,18:77:12345:2:"+specialHex(std::string(64,'a'))+L",18:4294967296:0:0:61,-18:77:0:0:61,18x:77:0:0:61,19:77:0:0:61,0:77:0:0:61,18:77:0:0:-,\r\n";
    check(reborn::atomicText(path,malformed),"write malformed remote blacklist fixture");loaded=readSpecialState(path);
    check(loaded.lanBlockedPeers.size()==1 && loaded.lanBlockedPeers.count(17),"reject malformed, orphan, zero and overflowing remote public profiles");
    std::wstring blacklist,profiles;
    for(DWORD id=1;id<=513;++id){blacklist+=std::to_wstring(id)+L",";profiles+=std::to_wstring(id)+L":77:10:0:"+specialHex(std::string(63,'a'))+L",";}
    check(profiles.size()>65536 && reborn::atomicText(path,L"[Special]\r\nBlacklist="+blacklist+L"\r\nLanBlockedPeers="+profiles+L"\r\n"),"write remote blacklist line beyond Windows profile API capacity");
    loaded=readSpecialState(path);check(loaded.lanBlockedPeers.size()==512 && loaded.lanBlockedPeers.count(512) && !loaded.lanBlockedPeers.count(513),"full remote blacklist read retains 512 bounded profiles without truncation");
    check(DeleteFileW(path.c_str())!=0,"remove isolated remote blacklist fixture");
}
static void testSocialLifecycle() {
    auto savedRoot=std::wstring(root);auto folder=reborn::rootPath()+L"\\social-checks-"+std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(folder.c_str(),nullptr);CreateDirectoryW((folder+L"\\RebornData").c_str(),nullptr);wcscpy_s(root,folder.c_str());
    check(loadAccount("SocialA") && createAccountCharacter("SocialA",77,150179999),"create social account A");DWORD a=localUserId;auto pathA=accountFile;
    check(loadAccount("SocialB") && createAccountCharacter("SocialB",77,150179999),"create social account B");DWORD b=localUserId;auto pathB=accountFile;
    NativeAccountRecord other;
    check(specialFindAccount(b,{},other) && specialAccountOnline(other),"active account lease marks owner online");
    check(specialFindAccount(a,{},other) && !specialAccountOnline(other),"released account lease marks account offline");
    check(!specialFriend(b) && specialFriend(a),"native follow rejects self and adds existing character");
    check(currentAchievementValues().value[34]==0,"one-way friendship does not count toward the reciprocal-friend achievement");
    check(!specialChoosePartner(a,1),"one-sided friend cannot establish intimacy");
    loadAccount("SocialA");check(specialFriend(b) && specialChoosePartner(b,1),"reciprocal friend can propose native relation kind 1");
    check(currentAchievementValues().value[34]==1,"two persisted friend lists count one reciprocal friendship");
    specialState.blacklist.insert(b);
    check(currentAchievementValues().value[34]==0,"a locally blocked identity is excluded from reciprocal-friend progress");
    specialState.blacklist.erase(b);
    specialFindAccount(b,{},other);check(!specialMutualPartner(other),"unconfirmed partner has ordinary friend relation");
    loadAccount("SocialB");check(specialChoosePartner(a,2),"second native intimacy kind is accepted");
    specialFindAccount(a,{},other);check(!specialMutualPartner(other),"different intimacy kinds cannot confirm a pair");
    check(specialChoosePartner(a,1),"matching native intimacy kind confirms pair");
    specialFindAccount(a,{},other);check(specialMutualPartner(other) && specialBuddyRelation(other)==1,"confirmed relation appears in native buddy row");
    auto before=specialState;accountFile=folder+L"\\missing\\account.ini";
    check(!specialRemoveFriend(a,true) && specialState.partner==before.partner && specialState.blacklist.empty(),"failed blacklist save rolls back friend and intimacy");accountFile=pathB;
    check(specialRemoveFriend(a,true) && specialState.blacklist.count(a) && !specialState.friends.count(a) && !specialState.partner,"blacklisting clears local friendship and partner atomically");
    loadAccount("SocialB");check(specialState.blacklist.count(a) && !specialFriend(a),"blacklist persists and blocks friend add");
    loadAccount("SocialA");specialFindAccount(b,{},other);check(!specialMutualPartner(other) && !specialChoosePartner(b,1),"other client cannot retain effective intimacy after block");
    loadAccount("SocialB");check(specialUnblock(a) && !specialState.friends.count(a),"unblock does not silently restore deleted friendship");
    check(specialFriend(a) && specialChoosePartner(a,1),"native intimacy can be reselected after restoring friendship");
    check(!specialChoosePartner(a,3) && !specialChoosePartner(b,1),"invalid relation kind and self relationship rejected");
    check(specialClearPartner(a) && !specialState.partner,"native clear-intimacy request removes selection");
    loadAccount("SocialB");check(!specialState.partner && specialState.friends.count(a),"clearing intimacy persists without deleting ordinary friend");
    accountLease.release();DeleteFileW(pathA.c_str());DeleteFileW(pathB.c_str());
    RemoveDirectoryW((folder+L"\\RebornData").c_str());RemoveDirectoryW(folder.c_str());wcscpy_s(root,savedRoot.c_str());
}
