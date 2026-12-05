#pragma once
static void seedAchievementPrerequisites(DWORD code) {
    const auto* spec=achievementSpec(code);
    if(!spec || !spec->prerequisite)return;
    seedAchievementPrerequisites(spec->prerequisite);
    specialState.achievementEarned.insert(spec->prerequisite);
    specialState.achievementUnread.insert(spec->prerequisite);
}
static void testAchievementExpansion() {
    check(loadAccount("ExpansionA") && createAccountCharacter("ExpansionA",77,150179999),"create isolated expansion account with a welcome balance");
    const auto fileA=accountFile;const DWORD idA=localUserId;std::wstring fileB;
    check(specialState.goldSpent==0 && specialState.combat.bestWinStreak==0 && currentAchievementValues().value[22]==0,"welcome balance and old lifetime totals never count as spending or a win streak");
    std::wstring levels=reborn::rootPath()+L"\\..\\..\\tests\\fixtures\\level-exp.ini";
    unsigned tested=0;const auto baselineState=specialState;const DWORD baselineExperience=accountExperience;
    for(const auto& spec:nativeAchievements)if(spec.kind==1 || spec.kind==20 || spec.kind==22){
        specialState=baselineState;accountExperience=baselineExperience;seedAchievementPrerequisites(spec.code);
        check(saveAccount(),"persist only the native prerequisite chain for this isolated threshold case");
        if(spec.kind==1){
            if(spec.threshold){DWORD xp=GetPrivateProfileIntW(L"Data",std::to_wstring(spec.threshold).c_str(),0,levels.c_str());
                check(xp && nativeAccountLevel(xp-1)==(int)spec.threshold-1 && nativeAccountLevel(xp)==(int)spec.threshold,"rank boundary agrees with the explicit source-snapshot test fixture");accountExperience=xp-1;
            }else characterCreated=false;
        }else if(spec.kind==20)specialState.combat.bestWinStreak=spec.threshold-1;
        else specialState.goldSpent=spec.threshold-1;
        auto earned=specialState.achievementEarned;
        check(!verifyAchievement(spec.code) && specialState.achievementEarned==earned,"each remaining condition rejects its below-threshold state without inventing a bitmap");
        if(spec.kind==1){characterCreated=true;accountExperience=spec.threshold?GetPrivateProfileIntW(L"Data",std::to_wstring(spec.threshold).c_str(),0,levels.c_str()):0;}
        else if(spec.kind==20)specialState.combat.bestWinStreak=spec.threshold;
        else specialState.goldSpent=spec.threshold;
        check(verifyAchievement(spec.code) && readSpecialState(fileA).achievementEarned.count(spec.code) && readSpecialState(fileA).achievementUnread.count(spec.code),"each of the 21 added conditions commits its exact original threshold and unread bit");
        drainAchievementResponses();unsigned responseCount=achievementResponses;
        check(verifyAchievement(spec.code) && readAchievement(spec.code) && readAchievement(spec.code),"added rank streak and spending awards support duplicate verification and repeated reads");
        drainAchievementResponses();check(achievementResponses==responseCount && !readSpecialState(fileA).achievementUnread.count(spec.code),"duplicate verification posts no notification and read removal is durable");++tested;
        specialState=baselineState;accountExperience=baselineExperience;
        check(saveAccount(),"remove synthetic prerequisite and award state before the next independent threshold case");
    }
    check(tested==21 && specialState.achievementEarned.empty(),"all remaining 21 rank streak and spending rows are exercised without retaining synthetic awards");
    specialState={};accountExperience=0;accountGold=600000;lastSettlement.clear();check(saveAccount(),"reset isolated account before real debit and result transactions");
    BYTE buy[40]={};field<WORD>(buy,28)=4;field<DWORD>(buy,32)=414006;
    HANDLE locked=CreateFileW(fileA.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    check(locked!=INVALID_HANDLE_VALUE,"deny atomic replace for the actual purchase transaction");purchase(buy);
    check(accountGold==600000 && !specialState.goldSpent && !ownedItems.count(414006) && !readSpecialState(fileA).goldSpent,"failed purchase restores balance inventory count and spending on disk and in memory");CloseHandle(locked);
    for(int i=0;i<5;++i)purchase(buy);
    check(accountGold==595000 && itemCounts.at(414006)==5 && specialState.goldSpent==5000 && readSpecialState(fileA).goldSpent==5000,"five actual successful 1000 G purchases record exactly 5000 G of spending");
    locked=CreateFileW(fileA.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    check(!verifyAchievement(4001) && !specialState.achievementEarned.count(4001) && specialState.goldSpent==5000,"failed wealth award save preserves committed spending and leaves no success bit");CloseHandle(locked);
    check(verifyAchievement(4001),"wealth award can retry from durable spending after a save failure");drainAchievementResponses();
    accountGold=0;purchase(buy);check(!accountGold && specialState.goldSpent==5000 && itemCounts.at(414006)==5,"insufficient balance cannot inflate spending or inventory");accountGold=595000;
    field<WORD>(buy,28)=2;purchase(buy);check(accountGold==595000 && specialState.goldSpent==5000,"mismatched native purchase group cannot count as a debit");
    check(loadAccount("ExpansionB") && createAccountCharacter("ExpansionB",88,120019999),"create isolated gift recipient for spending attribution");fileB=accountFile;DWORD idB=localUserId;
    check(loadAccount("ExpansionA"),"restore spending owner for gifting");BYTE gift[100]={};field<WORD>(gift,28)=4;field<DWORD>(gift,32)=414006;field<DWORD>(gift,36)=idB;text(gift+40,"ExpansionB");text(gift+68,"");
    locked=CreateFileW(fileA.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);specialSendGift(gift);
    check(accountGold==595000 && specialState.goldSpent==5000 && specialState.outbox.empty(),"failed gift purchase rolls back spending with outbox and balance");CloseHandle(locked);specialSendGift(gift);
    check(accountGold==594000 && specialState.goldSpent==6000 && specialState.outbox.size()==1 && readSpecialState(fileA).goldSpent==6000 && readSpecialState(fileB).goldSpent==0,"successful gifted purchase counts for the payer once and never the recipient");
    HeapFree(GetProcessHeap(),0,field<void*>(gift+40,4));HeapFree(GetProcessHeap(),0,field<void*>(gift+68,4));
    reborn::Profile profile;profile.mode=6;profile.session=L"Expansion-Settlement";auto match=fileA+L".match.ini",result=match+L".result.ini";
    reborn::BattleStats stats;stats.valid=1;stats.mode=6;stats.games=1;stats.wins=1;stats.outcome=1;
    auto resultText=[&]{return L"[Result]\r\nSession="+profile.session+L"\r\nComplete=1\r\nExperience=1\r\nGold=7\r\n"+reborn::battleStatsText(stats);};
    check(reborn::atomicText(result,resultText()),"write a bounded settlement fixture for the production commit path");
    check(!commitNativeSettlement(profile,fileB+L".match.ini",1,7) && localUserId==idA && specialState.combat.winStreak==0,"foreign account settlement path cannot extend a win streak");
    for(int i=0;i<3;++i){profile.session=L"Expansion-Win-"+std::to_wstring(i);check(reborn::atomicText(result,resultText()),"save unique consecutive settlement identity");
        check(commitNativeSettlement(profile,match,1,7),"valid native-shaped win commits through the production settlement function");auto before=specialState.combat;
        check(commitNativeSettlement(profile,match,1,7) && specialState.combat.winStreak==before.winStreak && specialState.combat.modes[6].games==before.modes[6].games,"replayed settlement session cannot duplicate wins or the current streak");}
    check(specialState.combat.winStreak==3 && specialState.combat.bestWinStreak==3 && accountExperience==3 && accountGold==594021 && specialState.goldSpent==6000,"three committed wins form one streak while rewards remain separate from spending");
    profile.session=L"Expansion-Loss";stats.wins=0;stats.outcome=0;check(reborn::atomicText(result,resultText()),"save a real-shaped loss settlement");
    locked=CreateFileW(fileA.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    check(!commitNativeSettlement(profile,match,1,7) && specialState.combat.winStreak==3 && accountExperience==3 && accountGold==594021,"failed loss settlement rolls back streak rewards and deduplication identity");CloseHandle(locked);
    check(commitNativeSettlement(profile,match,1,7) && specialState.combat.winStreak==0 && specialState.combat.bestWinStreak==3,"loss resets current continuity but preserves the maximum actually reached");
    check(verifyAchievement(3046),"previously reached streak can receive a delayed award without fabricating later wins");
    check(loadAccount("ExpansionA") && specialState.combat.winStreak==0 && specialState.combat.bestWinStreak==3 && specialState.goldSpent==6000,"new progress survives relogin with current and best streak separated");
    BYTE* detail=playerDetail(idA);check(field<DWORD>(detail+28,148)==3 && field<DWORD>(detail+28,152)==accountExperience && field<DWORD>(detail+28,156)==accountGold,"native player detail receives the recorded streak and genuine account rewards");
    auto legacy=std::wstring(root)+L"\\expansion-legacy.ini";
    check(reborn::atomicText(legacy,L"[Combat]\r\nVersion=2\r\nWinStreak=99\r\nBestWinStreak=99\r\n[CombatMode0]\r\nWins=99\r\nGames=99\r\n[Progress]\r\nGold=600000\r\n"),"write legacy totals without a recognized streak or spending schema");
    auto restored=readSpecialState(legacy);check(!restored.goldSpent && !restored.combat.winStreak && !restored.combat.bestWinStreak && restored.combat.modes.at(0).wins==99,"legacy total wins and balance cannot create unknown spending or continuity");
    check(reborn::atomicText(legacy,L"[Combat]\r\nVersion=3\r\nWinStreak=4\r\nBestWinStreak=3\r\n[AchievementProgress]\r\nVersion=1\r\nGoldSpent=-1\r\n"),"write inconsistent and negative new progress fixture");restored=readSpecialState(legacy);
    check(!restored.goldSpent && !restored.combat.winStreak && !restored.combat.bestWinStreak,"invalid current/maximum pair and negative spending are rejected");
    reborn::CombatHistory sequence;stats.wins=1;stats.outcome=1;stats.games=1;reborn::accumulateCombat(sequence,stats);stats.mode=0;reborn::accumulateCombat(sequence,stats);
    check(sequence.winStreak==2 && sequence.bestWinStreak==2,"verified victories can continue across different native modes");stats.games=0;stats.wins=0;reborn::accumulateCombat(sequence,stats);check(sequence.winStreak==2,"native uncounted result does not fabricate a game or victory");
    stats.games=1;stats.outcome=2;reborn::accumulateCombat(sequence,stats);check(!sequence.winStreak && sequence.bestWinStreak==2,"qualified draw breaks current streak while keeping observed maximum");
    specialState.goldSpent=0x7ffffff0u;recordGoldSpend(1000);check(specialState.goldSpent==0x7fffffffu,"lifetime spending saturates without wrapping at the signed native display bound");
    drainAchievementResponses();accountLease.release();for(const auto& path:{fileA,fileB,result,legacy})DeleteFileW(path.c_str());check(loadAccount("AchieveA"),"restore previous isolated test account after expansion checks");
}
