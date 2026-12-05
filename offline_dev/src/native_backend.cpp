#define WIN32_LEAN_AND_MEAN
#define _CRT_RAND_S
#include <windows.h>
#include <intrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <map>
#include <set>
#include <mutex>
#include <share.h>
#include <mshtml.h>
#include <oleacc.h>
#include "offline_frontend.h"
#include "display_settings.h"
#include "native_shop_catalog.h"
#include "native_progression.h"
#include "ime_compat.h"
#include "qa_isolation.h"
#include "local_pvp.h"
#include "dx9_compat.h"
#include "pvp_capture_qa.h"
#include "renderer_failure_guard.h"
#include "local_chat.h"
#include "account_store_guard.h"
#include "match_settlement.h"
#include "battle_receipt.h"
#include "room_player_count.h"

// Adapter for the retail MSVC 7.1 data layout. All response storage belongs to
// this DLL and stays valid until process exit; the retail handlers copy it.
static BYTE* game;
static BYTE* va(DWORD address) { return game + address - 0x400000; }
template<class T> static T& field(void* p, size_t offset) { return *(T*)((BYTE*)p + offset); }
static BYTE* allocate(size_t size) { return (BYTE*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size); }
static std::map<WORD, BYTE*> responses;
static std::string roomName = "Reborn", roomPassword, roomOptions = "RoomMode=FreeMode|GameMode=0|OverCondition=0|GameScene=4|ModeType=0";
static DWORD roomSlots=3;
static bool hasRoom;
static std::string characterName;
static DWORD avatarId=150179999;
static WORD characterSex=77;
static std::wstring accountFile;
static reborn::AccountLease accountLease;
static bool characterCreated=false;
static std::set<DWORD> ownedItems;
static std::map<DWORD,DWORD> itemCounts;
static DWORD equippedItems[6]={210041500,220014000,230014500,240135000,0,0};
static DWORD accountExperience=0, accountGold=0, accountGuideFlags=0;
struct TrainingRecordState { WORD grade; DWORD scores[3]; };
static TrainingRecordState trainingRecords[4]={};
static volatile LONG achievementProgressPending=0;
static std::wstring lastSettlement;
static std::mutex accountMutex;
static volatile LONG settlementReady=0;
static volatile LONG trainingReturnToHall=0;
static bool matchSettlementPending=false;
static void closeNativePopupPanels() {
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    if(!gui)return;
    auto getGui=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
    auto retPopup=(void (__thiscall*)(void*,DWORD,bool,bool))GetProcAddress(gui,"?Return@CDXPopupPanel@RMDXF@@QAEXK_N0@Z");
    auto closePopups=(void (__thiscall*)(void*))GetProcAddress(gui,"?UnregisterAllPopupPanels@CDXGUIManager@RMDXF@@QAEXXZ");
    if(!getGui)return;
    BYTE* mgr=getGui();
    if(!mgr)return;
    if(retPopup) {
        BYTE** begin=field<BYTE**>(mgr,0x20c);
        BYTE** end=field<BYTE**>(mgr,0x210);
        if(begin && end>begin && (size_t)(end-begin)<=32) {
            for(BYTE** it=begin;it<end;++it) {
                if(*it)retPopup(*it,1,false,true);
            }
        }
    }
    if(closePopups)closePopups(mgr);
}
static int trainingCourseIndex(DWORD trainingId) {
    if(trainingId>=1001 && trainingId<=1004)return (int)(trainingId-1001);
    if(trainingId<4)return (int)trainingId;
    return -1;
}
static std::string equipmentText() {
    std::string result;
    for(DWORD id:equippedItems) if(id) { if(!result.empty())result+='|';result+=std::to_string(id); }
    return result;
}
static volatile LONG matchRunning=0;
static volatile LONG lobbyClosing=0;
static HANDLE runMatchStopEvent=nullptr;
static wchar_t root[MAX_PATH], flashUrl[MAX_PATH*3], newsUrl[MAX_PATH*3];
static FILE* logFile;
using ActivateKeyboardLayoutFn = HKL (WINAPI *)(HKL, UINT);
static ActivateKeyboardLayoutFn originalActivateKeyboardLayout;
static volatile LONG keyboardLayoutLoopBlocks;

// Game.exe's WM_INPUTLANGCHANGE handler cycles its cached layout list and calls
// ActivateKeyboardLayout from sub_4198E0. On current TSF systems that activation
// posts another WM_INPUTLANGCHANGE, so only those three calls are suppressed.
// Other Game.exe callers and the separate patrix_md.dll import remain untouched.
__declspec(noinline) static HKL WINAPI guardedActivateKeyboardLayout(HKL layout, UINT flags) {
    const ULONG_PTR caller=(ULONG_PTR)_ReturnAddress();
    const ULONG_PTR gameBase=(ULONG_PTR)game;
    if(gameBase && caller>=gameBase+0x198e0 && caller<gameBase+0x199b9) {
        InterlockedIncrement(&keyboardLayoutLoopBlocks);
#ifdef REBORN_PAGE_QA
        if(logFile){fprintf(logFile,"QA_KEYBOARD_LAYOUT blocked caller=%p requested=%p current=%p flags=%u\n",
            (void*)caller,layout,GetKeyboardLayout(0),flags);fflush(logFile);}
#endif
        return GetKeyboardLayout(0);
    }
    return originalActivateKeyboardLayout?originalActivateKeyboardLayout(layout,flags):GetKeyboardLayout(0);
}

static bool installKeyboardLayoutLoopGuard() {
    BYTE* base=(BYTE*)GetModuleHandleW(nullptr);
    if(!base)return false;
    auto dos=(IMAGE_DOS_HEADER*)base;
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0)return false;
    auto nt=(IMAGE_NT_HEADERS32*)(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC)return false;
    const auto directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if(!directory.VirtualAddress || !directory.Size)return false;
    auto imports=(IMAGE_IMPORT_DESCRIPTOR*)(base+directory.VirtualAddress);
    const DWORD descriptorCount=directory.Size/sizeof(IMAGE_IMPORT_DESCRIPTOR);
    for(DWORD i=0;i<descriptorCount && imports[i].Name;++i) {
        const char* module=(const char*)(base+imports[i].Name);
        if(_stricmp(module,"USER32.dll")!=0 || !imports[i].OriginalFirstThunk)continue;
        auto names=(IMAGE_THUNK_DATA32*)(base+imports[i].OriginalFirstThunk);
        auto slots=(IMAGE_THUNK_DATA32*)(base+imports[i].FirstThunk);
        for(;names->u1.AddressOfData;++names,++slots) {
            if(IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal))continue;
            auto importName=(IMAGE_IMPORT_BY_NAME*)(base+names->u1.AddressOfData);
            if(strcmp((const char*)importName->Name,"ActivateKeyboardLayout")!=0)continue;
            auto current=(ActivateKeyboardLayoutFn)(ULONG_PTR)slots->u1.Function;
            if(!current || current==guardedActivateKeyboardLayout)return false;
            DWORD oldProtect=0;
            if(!VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),PAGE_READWRITE,&oldProtect))return false;
            originalActivateKeyboardLayout=current;
            auto previous=InterlockedExchangePointer((PVOID volatile*)&slots->u1.Function,(PVOID)guardedActivateKeyboardLayout);
            if(previous)originalActivateKeyboardLayout=(ActivateKeyboardLayoutFn)previous;
            DWORD ignored=0;bool restored=VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),oldProtect,&ignored)!=FALSE;
            FlushInstructionCache(GetCurrentProcess(),&slots->u1.Function,sizeof(slots->u1.Function));
            if(logFile){fprintf(logFile,"keyboard layout loop guard installed=1 iat=%p original=%p restoreProtection=%d\n",
                &slots->u1.Function,(void*)originalActivateKeyboardLayout,restored?1:0);fflush(logFile);}
            return true;
        }
    }
    if(logFile){fprintf(logFile,"keyboard layout loop guard installed=0 reason=import-not-found\n");fflush(logFile);}
    return false;
}
static DWORD localUserId=1,sharedRoomId=0,sharedSeat=0,seenRoomGeneration=0,launchedRound=0;
static bool resumeExistingMatch=false;
static bool pendingRoomEntryRefresh=false;
static DWORD pendingRoomEntryAt=0;
static BYTE* activeNativeScene() {
    auto getMgr=*(BYTE* (__cdecl**)())va(0x4f4928);
    BYTE* sm=getMgr?getMgr():nullptr;
    return sm?field<BYTE*>(sm,0x14):nullptr;
}
static reborn::chat::Client localChat;
static bool chatAvailable=false;
static reborn::pvp::Shared<reborn::pvp::Lobby> sharedLobby;
static reborn::pvp::Room activePvPRoom={};
static bool lockLobby() {
    if(!sharedLobby.data && !sharedLobby.open(L"Lobby.v4"))return false;
    if(!sharedLobby.lock())return false;
    auto& l=*sharedLobby.data;
    if(!l.version){l.version=reborn::pvp::version;l.nextId=1;}
    if(l.version!=reborn::pvp::version){sharedLobby.unlock();return false;}
    for(auto& room:l.rooms)if(room.id) {
        if(!reborn::pvp::alive(room.owner)){ZeroMemory(&room,sizeof(room));++l.revision;continue;}
        for(int i=1;i<reborn::maxPvpPlayers;++i)if(room.members[i].pid && !reborn::pvp::alive(room.members[i].pid)) {ZeroMemory(&room.members[i],sizeof(room.members[i]));reborn::pvp::resetReady(room);room.started=0;++room.generation;++l.revision;}
    }
    return true;
}
static reborn::pvp::Room* findRoom(DWORD id) {for(auto& r:sharedLobby.data->rooms)if(r.id==id)return &r;return nullptr;}
static void populateLanMember(reborn::pvp::Member& member);
static reborn::pvp::Member localMember() {
    reborn::pvp::Member m={};m.pid=reborn::pvp::participantId();m.id=localUserId;m.avatar=avatarId;m.sex=characterSex;
    memcpy(m.items,equippedItems,sizeof(m.items));strncpy_s(m.name,characterName.c_str(),_TRUNCATE);populateLanMember(m);return m;
}
static bool roomSnapshot(reborn::pvp::Room& snapshot) {
    if(!sharedRoomId || !lockLobby())return false;auto r=findRoom(sharedRoomId);bool ok=false;
    if(r)for(DWORD seat=0;seat<reborn::maxPvpPlayers;++seat)if(r->members[seat].pid==reborn::pvp::participantId()){sharedSeat=seat;ok=true;break;}
    if(ok)snapshot=*r;sharedLobby.unlock();return ok;
}
static void adoptRoom(const reborn::pvp::Room& r) {roomName=r.name;roomPassword=r.password;roomOptions=r.options;roomSlots=r.slots;hasRoom=true;seenRoomGeneration=r.generation;}
static bool leaveSharedRoom() {
    bool committed=!sharedRoomId;
    for(int attempt=0;!committed && attempt<3;++attempt){
        if(!lockLobby())return false;
        auto r=findRoom(sharedRoomId);
        if(r && sharedSeat<reborn::maxPvpPlayers && r->members[sharedSeat].pid==reborn::pvp::participantId()){
            if(sharedSeat==0)ZeroMemory(r,sizeof(*r));
            else{ZeroMemory(&r->members[sharedSeat],sizeof(r->members[sharedSeat]));reborn::pvp::resetReady(*r);r->started=0;++r->generation;}
            ++sharedLobby.data->revision;
        }
        committed=sharedLobby.unlock();
    }
    if(!committed)return false;
    sharedRoomId=0;seenRoomGeneration=0;launchedRound=0;pendingRoomEntryRefresh=false;activePvPRoom={};
    return true;
}
static HWND gameWindow;
static HINSTANCE adapterInstance;
static BYTE* resolutionSpin;
static const auto& sizes=reborn::displaySizes;
static reborn::DisplaySettings displaySettings;
static int displayChoice=0;
static void applyDisplay(bool save) {
    if(displayChoice<0 || displayChoice>(int)_countof(sizes)) displayChoice=0;
    if(!save) return;
    auto selected=displaySettings;
    if(displayChoice==(int)_countof(sizes)) {
        if(!reborn::chooseDisplay(adapterInstance,gameWindow,selected)) {
            displayChoice=reborn::displayIndex(displaySettings);
            if(resolutionSpin)field<int>(resolutionSpin,124)=displayChoice;
            return;
        }
    } else { selected.width=sizes[displayChoice][0];selected.height=sizes[displayChoice][1]; }
    if(!reborn::saveDisplay(selected)) {
        MessageBoxW(gameWindow,L"分辨率保存失败，请检查 RebornData 目录。",L"Patrix Reborn",MB_OK|MB_ICONERROR);return;
    }
    displaySettings=selected;displayChoice=reborn::displayIndex(selected);
    if(resolutionSpin)field<int>(resolutionSpin,124)=displayChoice;
}
static char __fastcall settingsPanel(BYTE* self,void*,void* panel,void* name) {
    auto original=(char (__thiscall*)(void*,void*,void*))va(0x474150);
    char result=original(self,panel,name);
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto control=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
    auto clear=(void (__thiscall*)(void*))GetProcAddress(gui,"?RemoveAllItems@CDXSpinBox@RMDXF@@QAEXXZ");
    auto add=(long (__thiscall*)(void*,const wchar_t*))GetProcAddress(gui,"?AddItem@CDXSpinBox@RMDXF@@QAEJPB_W@Z");
    if(result && control && clear && add && field<void*>(self,24)) {
        resolutionSpin=control(field<void*>(self,24),2);
        if(resolutionSpin) {
            clear(resolutionSpin);
            for(const auto& size:sizes) { wchar_t label[40]; swprintf_s(label,L"%d x %d",size[0],size[1]); add(resolutionSpin,label); }
            add(resolutionSpin,L"自定义分辨率...");
            field<int>(resolutionSpin,124)=displayChoice;
            // RMGUI CDXPanel::SetAllControlsEnabled uses bit 0x20 at +56.
            // The retail fixed-resolution selector is disabled in its layout.
            field<BYTE>(resolutionSpin,56)|=0x20;
            auto tooltip=(void (__thiscall*)(void*,const wchar_t*))GetProcAddress(gui,"?SetToolTip@CDXControl@RMDXF@@QAEXPB_W@Z");
            if(tooltip)tooltip(resolutionSpin,L"保存后，下次进入对局时应用。选择“自定义分辨率”可输入宽度和高度。");
        }
    }
    return result;
}

static std::wstring wide(const std::string& value) {
    int n=MultiByteToWideChar(CP_ACP,0,value.data(),(int)value.size(),nullptr,0);
    std::wstring result(n,L'\0'); MultiByteToWideChar(CP_ACP,0,value.data(),(int)value.size(),result.data(),n); return result;
}
static std::string ansi(const std::wstring& value) {
    int n=WideCharToMultiByte(CP_ACP,0,value.data(),(int)value.size(),nullptr,0,nullptr,nullptr);
    std::string result(n,'\0'); WideCharToMultiByte(CP_ACP,0,value.data(),(int)value.size(),result.data(),n,nullptr,nullptr); return result;
}
#include "native_special_state.h"
static NativeSpecialState nativeOfflineTeam;
static bool nativeLanTeamSync(bool notify=false,bool force=false);
static void nativeLanTeamChannel();
static bool syncNativeLanProfile(bool force=false);
static bool lookupNativeLanProfile(DWORD id,reborn::lan::PlayerProfile& p,bool& online);
static void populateLanMember(reborn::pvp::Member& member) {
    if(!reborn::lan::configured())return;
    const DWORD defaults[]={210041500,220014000,230014500,240135000};
    for(int slot=0;slot<4;++slot)if(!specialActive(member.items[slot]))member.items[slot]=defaults[slot];
    if(!specialActive(member.avatar))member.avatar=150179999;
    for(const auto& entry:shopItems)if(specialActive((DWORD)entry.item) && member.inventoryCount<200)member.inventory[member.inventoryCount++]=(DWORD)entry.item;
    for(int slot=0;slot<5;++slot)specialEnhancementSnapshot(member.enhancements[slot],specialState,ownedItems,slot==4?member.avatar:member.items[slot],specialNow());
}
static bool saveAccount();
// These entry points run with accountMutex already held, including login.
static bool recoverMatchSettlementLocked(bool notify=true);
static bool loadAccount(const std::string& name) {
    if(matchRunning || name.empty() || name.size()>128)return false;
    unsigned long long hash=14695981039346656037ULL;
    for(wchar_t ch:wide(name)) { hash^=ch; hash*=1099511628211ULL; }
    wchar_t path[MAX_PATH]; swprintf_s(path,L"%s\\RebornData\\native-%016llx.ini",root,hash);
    CreateDirectoryW((std::wstring(root)+L"\\RebornData").c_str(),nullptr);
    reborn::StoreGate gate(root);if(!gate || !specialRecoverTeamTransfer() || !accountLease.acquire(path))return false;
    localUserId=(DWORD)((hash^(hash>>32))&0x7ffffffe)+1;accountFile=path;
    if(reborn::lan::configured() && !sharedLobby.bindAccount(accountFile,localUserId))return false;
    wchar_t value[128]; GetPrivateProfileStringW(L"Character",L"Name",L"",value,128,path);
    characterName=ansi(value); characterCreated=!characterName.empty() && GetPrivateProfileIntW(L"Character",L"Created",0,path)!=0;
    avatarId=GetPrivateProfileIntW(L"Character",L"Avatar",150179999,path);
    characterSex=(WORD)GetPrivateProfileIntW(L"Character",L"Sex",77,path);
    accountExperience=GetPrivateProfileIntW(L"Progress",L"Experience",0,path);
    accountGold=GetPrivateProfileIntW(L"Progress",L"Gold",0,path);
    accountGuideFlags=GetPrivateProfileIntW(L"Progress",L"GuideFlags",0,path);
    ZeroMemory(trainingRecords,sizeof(trainingRecords));
    for(int i=0;i<4;++i) {
        wchar_t key[32];
        swprintf_s(key,L"Grade%d",i);
        trainingRecords[i].grade=(WORD)min(GetPrivateProfileIntW(L"Training",key,0,path),4u);
        for(int rank=0;rank<3;++rank) {
            swprintf_s(key,L"Score%d_%d",i,rank);
            trainingRecords[i].scores[rank]=GetPrivateProfileIntW(L"Training",key,0,path);
        }
    }
    wchar_t session[128];GetPrivateProfileStringW(L"Progress",L"LastSettlement",L"",session,_countof(session),path);lastSettlement=session;
    specialState=readSpecialState(path);
    if(reborn::lan::configured()){specialCopyTeam(nativeOfflineTeam,specialState);specialClearTeam(specialState);}
    specialRefreshTeam();
    ownedItems.clear();
    itemCounts.clear();
    wchar_t inventory[16384];GetPrivateProfileStringW(L"Inventory",L"Owned",L"",inventory,_countof(inventory),path);
    wchar_t* next=nullptr;
    for(wchar_t* token=wcstok_s(inventory,L",",&next);token;token=wcstok_s(nullptr,L",",&next)) {
        DWORD id=wcstoul(token,nullptr,10);auto item=nativeShopItem(id);
        if(item) {
            ownedItems.insert(id);
            if(item->group==4) {
                std::wstring key=L"Count"+std::to_wstring(id);
                DWORD count=GetPrivateProfileIntW(L"Inventory",key.c_str(),1,path);
                itemCounts[id]=min(count,1000000u);
                if(!itemCounts[id]){ownedItems.erase(id);itemCounts.erase(id);}
            }
        }
    }
    const DWORD defaults[]={210041500,220014000,230014500,240135000,0,0};
    for(int i=0;i<6;++i) {
        wchar_t key[16];swprintf_s(key,L"Slot%d",i);
        DWORD id=GetPrivateProfileIntW(L"Inventory",key,defaults[i],path);
        auto item=nativeShopItem(id);
        equippedItems[i]=!id?0:(item && item->group==2 && id/10000000==(DWORD)(21+i))?id:defaults[i];
        if(equippedItems[i])ownedItems.insert(equippedItems[i]);
    }
    if(nativeShopItem(avatarId))ownedItems.insert(avatarId);
    specialNormalizeEquipment();
    if(characterCreated && !specialState.teamIcon.empty() &&
       (GetPrivateProfileIntW(L"Special",L"IconHash",0,path)!=specialState.iconHash ||
        specialUnhex(specialRead(path,L"Special",L"TeamIcon"))!=specialState.teamIcon) && !saveAccount())return false;
    chatAvailable=reborn::lan::configured() || localChat.open();
    InterlockedExchange(&achievementProgressPending,characterCreated?1:0);
    InterlockedExchange(&settlementReady,0);
    matchSettlementPending=false;
    // loginCharacter constructs the native profile from these restored values.
    // Sending the post-match refresh while that UI is still being built crashes.
    if(characterCreated)recoverMatchSettlementLocked(false);
    if(characterCreated && reborn::lan::configured())nativeLanTeamSync(false,true);
    return true;
}
static bool saveAccount() {
    if(!accountLease.owns(accountFile))return false;
    reborn::StoreGate gate(root);if(!gate || !specialRecoverTeamTransfer())return false;
    specialSyncTeamState();
    CreateDirectoryW(reborn::dataPath().c_str(),nullptr);
    std::wstring content=L"[Character]\r\nName="+wide(characterName)+L"\r\nAvatar="+std::to_wstring(avatarId)+L"\r\nSex="+std::to_wstring(characterSex)+L"\r\nCreated=1\r\n[Progress]\r\nExperience="+std::to_wstring(accountExperience)+L"\r\nGold="+std::to_wstring(accountGold)+L"\r\nLastSettlement="+lastSettlement+L"\r\n";
    if(accountGuideFlags)content+=L"GuideFlags="+std::to_wstring(accountGuideFlags)+L"\r\n";
    bool hasTraining=false;
    for(int i=0;i<4;++i)if(trainingRecords[i].grade || trainingRecords[i].scores[0])hasTraining=true;
    if(hasTraining) {
        content+=L"[Training]\r\n";
        for(int i=0;i<4;++i) {
            if(!trainingRecords[i].grade && !trainingRecords[i].scores[0])continue;
            content+=L"Grade"+std::to_wstring(i)+L"="+std::to_wstring(trainingRecords[i].grade)+L"\r\n";
            for(int rank=0;rank<3;++rank) {
                if(trainingRecords[i].scores[rank])
                    content+=L"Score"+std::to_wstring(i)+L"_"+std::to_wstring(rank)+L"="+std::to_wstring(trainingRecords[i].scores[rank])+L"\r\n";
            }
        }
    }
    content+=L"[Inventory]\r\nOwned=";
    for(DWORD id:ownedItems)content+=std::to_wstring(id)+L",";
    content+=L"\r\n";
    for(int i=0;i<6;++i)content+=L"Slot"+std::to_wstring(i)+L"="+std::to_wstring(equippedItems[i])+L"\r\n";
    for(const auto& entry:itemCounts)content+=L"Count"+std::to_wstring(entry.first)+L"="+std::to_wstring(entry.second)+L"\r\n";
    if(reborn::lan::configured()){
        auto disk=readSpecialState(accountFile);if(disk.teamRevision>nativeOfflineTeam.teamRevision)specialCopyTeam(nativeOfflineTeam,disk);
        auto persisted=specialState;specialCopyTeam(persisted,nativeOfflineTeam);content+=serializeSpecialState(persisted);
    }else content+=serializeSpecialState(specialState);
    bool saved=reborn::atomicText(accountFile,content);if(saved)InterlockedExchange(&achievementProgressPending,1);return saved;
}
static bool createAccountCharacter(const std::string& name,WORD sex,DWORD avatar) {
    if(characterCreated)return true;
    std::string beforeName=characterName;WORD beforeSex=characterSex;DWORD beforeAvatar=avatarId,beforeGold=accountGold;
    auto beforeOwned=ownedItems;
    characterName=name;characterSex=sex;avatarId=avatar;accountGold=600000;
    if(nativeShopItem(avatar))ownedItems.insert(avatar);
    if(saveAccount()){characterCreated=true;return true;}
    characterName=beforeName;characterSex=beforeSex;avatarId=beforeAvatar;accountGold=beforeGold;ownedItems=beforeOwned;
    return false;
}
static HWND lobbyLifecycleWindow;
static void requestLobbyBattleState(bool active);
static constexpr UINT roomBotMenuCommand=0x1fe0;
static int roomOptionFrom(const std::string& options,const char* key,int fallback) {
    std::string needle=std::string(key)+"="; size_t pos=options.find(needle);
    return pos==std::string::npos?fallback:atoi(options.c_str()+pos+needle.size());
}
static int roomOption(const char* key,int fallback) {
    return roomOptionFrom(roomOptions,key,fallback);
}
static bool isBotFillMode(int mode) { return mode==0 || mode==4 || mode==5 || mode==6; }
static int countOpenRoomSlots(DWORD slots) {
    DWORD mask=(slots&0xffffu)|1u; int count=0;
    for(int bit=0;bit<16;++bit)if(mask&(1u<<bit))++count;
    return count;
}
static bool roomAutoBotEnabled() {
    return isBotFillMode(roomOption("GameMode",0)) && roomOption("AutoBot",1)!=0;
}
static std::string withRoomAutoBotOption(const std::string& options,bool enabled) {
    std::string out;
    size_t start=0;
    while(start<=options.size()) {
        size_t sep=options.find("|",start);
        std::string token=sep==std::string::npos?options.substr(start):options.substr(start,sep-start);
        if(!token.empty() && token.rfind("AutoBot=",0)!=0) {
            if(!out.empty())out+="|";
            out+=token;
        }
        if(sep==std::string::npos)break;
        start=sep+1;
    }
    if(isBotFillMode(roomOptionFrom(out,"GameMode",0))) {
        std::string tag=enabled?"|AutoBot=1":"|AutoBot=0";
        if(out.size()+tag.size()<sizeof(reborn::pvp::Room::options))out+=tag;
    }
    return out;
}
static std::wstring roomBotSummaryText() {
    int mode=roomOption("GameMode",0);
    if(!isBotFillMode(mode))return L"";
    int slots=countOpenRoomSlots(roomSlots);
    if(roomOption("AutoBot",1)!=0) {
        if(mode==6)return slots==1 ? L"单人防卫：独自参战，不补AI队友。" :
            L"防卫队友：开局补齐至"+std::to_wstring(slots)+L"人（包含真人，空位由AI队友补齐；F8 或 /ai 可切换）";
        return L"AI自动补位：已开启（开局按"+std::to_wstring(slots)+L"人补齐AI队友与敌人，玩家占座优先；按 F8 或输入 /ai 切换）";
    }
    return L"AI自动补位：已关闭（开局仅真实玩家参战；按 F8 或输入 /ai 开启）";
}
static void syncRoomBotMenu() {
    HWND targetWindow=(lobbyLifecycleWindow && IsWindow(lobbyLifecycleWindow))?lobbyLifecycleWindow:gameWindow;
    if(!targetWindow || !IsWindow(targetWindow))return;
    HMENU menu=GetSystemMenu(targetWindow,FALSE);
    if(!menu)return;
    bool canToggle=hasRoom && isBotFillMode(roomOption("GameMode",0)) && (!sharedRoomId || sharedSeat==0);
    CheckMenuItem(menu,roomBotMenuCommand,MF_BYCOMMAND|(roomAutoBotEnabled()?MF_CHECKED:MF_UNCHECKED));
    EnableMenuItem(menu,roomBotMenuCommand,MF_BYCOMMAND|(canToggle?MF_ENABLED:MF_GRAYED));
}
static bool publishPvPRoom() {
#ifdef REBORN_PAGE_QA
    wchar_t disabled[2];if(roomOption("GameMode",0)==6 && GetEnvironmentVariableW(L"REBORN_QA_DISABLE_COOPERATIVE_PVE",disabled,2))return false;
#endif
    if(!reborn::pvp::sharedMode(roomOption("GameMode",0)) || !lockLobby())return false;
    for(auto& r:sharedLobby.data->rooms)if(!r.id) {
        r={};r.id=sharedLobby.data->nextId++;r.owner=reborn::pvp::participantId();roomSlots=(roomSlots&0xffffu)|1u;r.slots=roomSlots;r.generation=1;
        strncpy_s(r.name,roomName.c_str(),_TRUNCATE);strncpy_s(r.password,roomPassword.c_str(),_TRUNCATE);strncpy_s(r.options,roomOptions.c_str(),_TRUNCATE);
        r.members[0]=localMember();sharedRoomId=r.id;sharedSeat=0;++sharedLobby.data->revision;break;
    }
    if(!sharedLobby.unlock()){sharedRoomId=0;sharedSeat=0;return false;}
    return sharedRoomId!=0;
}
static bool commitNativeSettlementLocked(const reborn::Profile& profile,const std::wstring& path,DWORD experience,DWORD gold,bool notify=true) {
    if(!characterCreated || profile.session.empty() || accountFile+L".match.ini"!=path || experience>20000000 || gold>20000000)return false;
    wchar_t session[128];GetPrivateProfileStringW(L"Result",L"Session",L"",session,_countof(session),(path+L".result.ini").c_str());
    if(profile.session!=session || GetPrivateProfileIntW(L"Result",L"Complete",0,(path+L".result.ini").c_str())!=1)return false;
    if(lastSettlement==profile.session)return true;
    DWORD beforeXP=accountExperience,beforeGold=accountGold;std::wstring beforeSession=lastSettlement;
    auto beforeCombat=specialState.combat;auto stats=reborn::readBattleStats(path+L".result.ini");
    if(stats.mode==(DWORD)profile.mode && reborn::validBattleStats(stats)) {
        reborn::accumulateCombat(specialState.combat,stats);
        if(profile.mode!=6 && !profile.pvpSession.empty() && profile.pvpSeat>=0 && profile.pvpSeat<reborn::maxPvpPlayers) {
            DWORD ownTeam=profile.pvpTeams[profile.pvpSeat];
            if(ownTeam) {
                DWORD opponentTeam=0;
                for(int s=0;s<reborn::maxPvpPlayers;++s) {
                    if(!(profile.pvpMask&(1u<<s)) || s==profile.pvpSeat)continue;
                    if(profile.mode!=4 && (s%2)==(profile.pvpSeat%2))continue;
                    if(profile.pvpTeams[s] && profile.pvpTeams[s]!=ownTeam){opponentTeam=profile.pvpTeams[s];break;}
                }
                if(opponentTeam)reborn::accumulateTeamCombat(specialState.combat,stats,ownTeam,opponentTeam,experience);
            }
        }
    } else specialState.combat.winStreak=0; // Unknown result breaks recorded continuity, never the observed maximum.
    accountExperience=(DWORD)min(0x7fffffffULL,ULONGLONG(accountExperience)+experience);
    accountGold=(DWORD)min(0x7fffffffULL,ULONGLONG(accountGold)+gold);lastSettlement=profile.session;
    bool saved=saveAccount();
    if(saved){if(notify)InterlockedExchange(&settlementReady,1);}
    else {accountExperience=beforeXP;accountGold=beforeGold;lastSettlement=beforeSession;specialState.combat=beforeCombat;}
    if(logFile){fprintf(logFile,"settlement applied=%d xp=%lu gold=%lu level=%d streak=%lu best=%lu\n",saved,experience,gold,nativeAccountLevel(accountExperience),specialState.combat.winStreak,specialState.combat.bestWinStreak);fflush(logFile);}
    return saved;
}
static bool commitNativeSettlement(const reborn::Profile& profile,const std::wstring& path,DWORD experience,DWORD gold) {
    std::lock_guard<std::mutex> resultLock(accountMutex);
    return commitNativeSettlementLocked(profile,path,experience,gold);
}
static bool recoverMatchSettlementLocked(bool notify) {
    const auto path=accountFile+L".match.ini";
    reborn::Profile profile;reborn::MatchSettlement reward;
    auto status=reborn::readMatchSettlement(path,localUserId,lastSettlement,profile,reward);
    if(status==reborn::MatchSettlementStatus::None || status==reborn::MatchSettlementStatus::Invalid){
        auto receipt=reborn::recoverBattleReceipt(path,localUserId,lastSettlement);
        if(receipt==reborn::BattleReceiptRecovery::WriteFailed){matchSettlementPending=true;return false;}
        if(receipt==reborn::BattleReceiptRecovery::Restored){
            if(logFile){fprintf(logFile,"LAN settlement receipt restored\n");fflush(logFile);}
            status=reborn::readMatchSettlement(path,localUserId,lastSettlement,profile,reward);
        }
    }
    matchSettlementPending=status==reborn::MatchSettlementStatus::Ready;
    if(!matchSettlementPending)return true;
    bool saved=commitNativeSettlementLocked(profile,path,reward.experience,reward.gold,notify);
    matchSettlementPending=!saved;
    if(logFile){fprintf(logFile,"%s settlement recovery saved=%d won=%lu xp=%lu gold=%lu\n",profile.mode==6?"PvE":"PvP",saved,reward.won,reward.experience,reward.gold);fflush(logFile);}
    return saved;
}
static DWORD WINAPI runMatch(void*) {
    std::unique_lock<std::mutex> lock(accountMutex);
    if(!recoverMatchSettlementLocked()) {
        InterlockedExchange(&matchRunning,0);lock.unlock();
        MessageBoxW(gameWindow,L"上次对局的奖励尚未保存，暂时无法开始下一局。请检查 RebornData 目录后重试，奖励记录会保留。",L"Patrix Reborn",MB_OK|MB_ICONERROR);
        return 1;
    }
    reborn::Profile profile; profile.name=wide(characterName); profile.avatar=specialActive(avatarId)?avatarId:150179999;
    const DWORD defaults[]={210041500,220014000,230014500,240135000};
    for(int i=0;i<4;++i)profile.equippedItems[i]=specialActive(equippedItems[i])?equippedItems[i]:defaults[i];
    bool doubleExperience=specialBonus(false)==2;
    bool doubleGold=specialBonus(true)==2;
    profile.experience=accountExperience;profile.gold=accountGold;
    FILETIME now;GetSystemTimeAsFileTime(&now);
    profile.session=std::to_wstring(now.dwHighDateTime)+L"-"+std::to_wstring(now.dwLowDateTime)+L"-"+std::to_wstring(GetCurrentProcessId());
    profile.mode=roomOption("GameMode",0); profile.scene=roomOption("GameScene",profile.mode==6?0:4);
    profile.difficulty=roomOption("Difficulty",0);
    // Retail PVE GameScene is a six-entry map/difficulty menu: Sky 0..2,
    // Zodiac 3..5. Explicit Difficulty belongs to the retained direct-map API.
    if(profile.mode==6 && roomOption("Difficulty",-1)<0 && profile.scene>=0 && profile.scene<6) {
        const int choice=profile.scene;
        profile.scene=choice/3;profile.difficulty=choice%3;
        if(logFile)fprintf(logFile,"Match native PVE choice=%d scene=%d difficulty=%d\n",choice,profile.scene,profile.difficulty);
    }
    if(reborn::recoverableSettlementMode(profile.mode)) {
        profile.settlementVersion=1;profile.settlementOwner=localUserId;
        profile.experienceMultiplier=doubleExperience?2:1;profile.goldMultiplier=doubleGold?2:1;
    }
    profile.overCondition=roomOption("OverCondition",0);
    // Retail NewRoom emits ModeType=1 for 道具战 and 0 for 激斗.
    profile.itemMode=(profile.mode==0 && roomOption("ModeType",1)!=0)?1:0;
    {
        DWORD effectiveSlots=(activePvPRoom.id && sharedRoomId==activePvPRoom.id)?activePvPRoom.slots:roomSlots;
        effectiveSlots=(effectiveSlots&0xffffu)|1u;
        int slotCount=countOpenRoomSlots(effectiveSlots);
        const bool autoBot=roomOption("AutoBot",1)!=0;
        if(autoBot && isBotFillMode(profile.mode) && slotCount>=2)
            profile.botTargetPlayers=slotCount;
        else
            profile.botTargetPlayers=0;
        if(logFile)fprintf(logFile,"Match roster mode=%d open=0x%04lX target=%d auto=%d\n",profile.mode,effectiveSlots,profile.botTargetPlayers,autoBot);
    }
    if(reborn::pvp::sharedMode(profile.mode) && activePvPRoom.id && activePvPRoom.started && reborn::pvp::occupied(activePvPRoom)>1 && sharedRoomId==activePvPRoom.id) {
        const auto& r=activePvPRoom;wchar_t session[96];swprintf_s(session,L"%x-%x-%x",r.owner,r.id,r.started);
        profile.pvpSession=session;profile.pvpSeat=(int)sharedSeat;profile.pvpMask=reborn::pvp::occupied(r);
        for(int i=0;i<reborn::maxPvpPlayers;++i){const auto& member=r.members[i];profile.pvpIds[i]=member.id;profile.pvpNames[i]=wide(member.name);profile.pvpAvatars[i]=member.avatar;memcpy(profile.pvpItems[i],member.items,sizeof(member.items));
            if(reborn::lan::configured() && member.pid){profile.inventoryMask|=1u<<i;for(DWORD j=0;j<min(member.inventoryCount,200u);++j)profile.inventoryItems[i].push_back(member.inventory[j]);memcpy(profile.enhancements[i],member.enhancements,sizeof(member.enhancements));}}
        if(reborn::lan::configured()) {
            nativeLanTeamSync(false,true);
            syncNativeLanProfile(true);
            if(profile.pvpSeat>=0 && profile.pvpSeat<reborn::maxPvpPlayers)profile.pvpTeams[profile.pvpSeat]=specialState.team;
            for(int seat=0;seat<reborn::maxPvpPlayers;++seat) {
                if(!(profile.pvpMask&(1u<<seat)) || seat==profile.pvpSeat || !profile.pvpIds[seat])continue;
                reborn::lan::PlayerProfile remote={};bool online=false;
                if(lookupNativeLanProfile(profile.pvpIds[seat],remote,online) && remote.team)
                    profile.pvpTeams[seat]=remote.team;
            }
        }
        auto accounts=specialAccounts();
        for(const auto& record:accounts)for(int seat=0;seat<reborn::maxPvpPlayers;++seat)if(!profile.pvpTeams[seat] && record.id==profile.pvpIds[seat])profile.pvpTeams[seat]=specialEffectiveTeam(record,accounts);
    }
    if(profile.mode==3) { profile.scene=roomOption("TrainingID",1001); if(profile.scene>=0 && profile.scene<4) profile.scene+=1001; }
    auto snapshotEnhance=[&](int seat,const NativeSpecialState& state,const std::set<DWORD>& owned) {
        for(int slot=0;slot<5;++slot) {
            DWORD target=slot==4?(profile.pvpSession.empty()?profile.avatar:profile.pvpAvatars[seat]):profile.pvpSession.empty()?profile.equippedItems[slot]:profile.pvpItems[seat][slot];
            specialEnhancementSnapshot(profile.enhancements[seat][slot],state,owned,target,specialNow());
        }
    };
    auto snapshotInventory=[&](int seat,const NativeSpecialState& state,const std::set<DWORD>& owned) {
        profile.inventoryMask|=1u<<seat;
        profile.inventoryItems[seat].clear();
        for(const auto& entry:shopItems)if(specialRecordActive(state,owned,(DWORD)entry.item,specialNow()))
            profile.inventoryItems[seat].push_back((DWORD)entry.item);
    };
    if(profile.pvpSession.empty()){snapshotEnhance(0,specialState,ownedItems);snapshotInventory(0,specialState,ownedItems);}
    else for(const auto& record:specialAccounts())for(int seat=0;seat<reborn::maxPvpPlayers;++seat)if(record.id==profile.pvpIds[seat] && (!reborn::lan::configured() || record.id==localUserId)) {
        for(int slot=0;slot<4;++slot)if(!specialRecordActive(record.special,record.owned,profile.pvpItems[seat][slot],specialNow()))profile.pvpItems[seat][slot]=defaults[slot];
        if(!specialRecordActive(record.special,record.owned,profile.pvpAvatars[seat],specialNow()))profile.pvpAvatars[seat]=150179999;
        snapshotEnhance(seat,record.special,record.owned);
        snapshotInventory(seat,record.special,record.owned);
    }
    // A random room choice is resolved within its own mode's map table.
    if(profile.scene==-1) profile.scene=profile.mode==6?(GetTickCount()%2):(GetTickCount()%7);
    reborn::normalize(profile);
    std::wstring path=accountFile+L".match.ini";
    bool processReentry=resumeExistingMatch;resumeExistingMatch=false;
    if(processReentry){
        reborn::Profile original;
        bool valid=reborn::loadProfile(path,original) && original.mode==6 && original.pvpSeat>0 &&
            original.pvpSession==profile.pvpSession && original.pvpSeat==profile.pvpSeat && original.pvpMask==profile.pvpMask &&
            original.settlementOwner==localUserId && original.session!=lastSettlement && !original.reentryToken.empty();
        for(int i=0;i<reborn::maxPvpPlayers && valid;++i)valid=original.pvpIds[i]==profile.pvpIds[i];
        if(!valid){InterlockedExchange(&matchRunning,0);return 1;}
        profile=original;
        if(logFile){fprintf(logFile,"LAN lobby process restored original battle seat=%d round=%lu\n",profile.pvpSeat,activePvPRoom.started);fflush(logFile);}
    }
    if(!processReentry && profile.settlementVersion && !profile.pvpSession.empty() && reborn::lan::configured() && !reborn::issueBattleReceipt(profile)){
        InterlockedExchange(&matchRunning,0);return 1;
    }
    if(!reborn::saveProfile(path,profile)) { InterlockedExchange(&matchRunning,0); return 1; }
    lock.unlock();
#ifdef REBORN_COMMERCE_QA
    std::wstring executable=std::wstring(root)+L"\\PatrixProgressionQA.exe";
#elif defined(REBORN_LOCAL_PVP_QA)
    std::wstring executable=std::wstring(root)+L"\\PatrixLocalPvPQA.exe";
#else
    std::wstring executable=std::wstring(root)+L"\\PatrixReborn.exe";
#endif
#ifdef REBORN_PAGE_QA
    wchar_t coopQA[2];if(GetEnvironmentVariableW(L"REBORN_PAGE_QA_COOPERATIVE_PVE",coopQA,2))executable=std::wstring(root)+L"\\PatrixLocalPvPQA.exe";
    wchar_t resultQA[2];if(GetEnvironmentVariableW(L"REBORN_PAGE_QA_PVE_RESULT",resultQA,2))executable=std::wstring(root)+L"\\PatrixProgressionQA.exe";
    wchar_t naturalQA[2];if(GetEnvironmentVariableW(L"REBORN_PAGE_QA_NATURAL_PVE",naturalQA,2))executable=std::wstring(root)+L"\\PatrixGunplayQA.exe";
#endif
    STARTUPINFOW startup={sizeof(startup)}; PROCESS_INFORMATION process={};
    bool recoverAfterRoomReset=false;
    for(unsigned attempt=0;;++attempt){
    std::wstring args=L"\""+executable+L"\" --match \""+path+L"\""+((attempt || processReentry)?L" --reenter":L"");
    if(profile.mode==6 && !profile.reentryToken.empty())args+=L" --lobby-parent "+std::to_wstring(GetCurrentProcessId());
    requestLobbyBattleState(true);
    if(CreateProcessW(executable.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,root,&startup,&process)) {
        if(logFile) { fprintf(logFile,"local match pid=%lu scene=%d requestedMode=%d\n",process.dwProcessId,profile.scene,roomOption("GameMode",0)); fflush(logFile); }
        CloseHandle(process.hThread);
        WaitForSingleObject(process.hProcess,INFINITE);DWORD exitCode=1;GetExitCodeProcess(process.hProcess,&exitCode);CloseHandle(process.hProcess);
        requestLobbyBattleState(false);
        if(logFile){fprintf(logFile,"local match ended pid=%lu exit=0x%08lX complete=%d\n",process.dwProcessId,exitCode,exitCode==0);fflush(logFile);}
        std::wstring resultPath=path+L".result.ini";wchar_t session[128];
        GetPrivateProfileStringW(L"Result",L"Session",L"",session,_countof(session),resultPath.c_str());
        if(reborn::recoverableSettlementMode(profile.mode)) {
            // A native complete result is durable before the result screen closes.
            // An abnormal exit afterwards must not discard that completed match.
            std::unique_lock<std::mutex> resultLock(accountMutex);recoverMatchSettlementLocked();
            recoverAfterRoomReset=lastSettlement!=profile.session && !profile.receiptToken.empty();
            if(exitCode && attempt<2 && profile.mode==6 && profile.pvpSeat>0 && !profile.reentryToken.empty() &&
               profile.session!=lastSettlement && !matchSettlementPending){
                reborn::pvp::Room room={};
                if(roomSnapshot(room) && room.started && room.id==activePvPRoom.id && room.started==activePvPRoom.started){
                    if(logFile){fprintf(logFile,"LAN battle process reentry attempt=%u seat=%d round=%lu\n",attempt+1,profile.pvpSeat,room.started);fflush(logFile);}
                    continue;
                }
            }
            if(exitCode && profile.mode==6 && profile.pvpSeat==0 && !profile.reentryToken.empty() &&
               profile.session!=lastSettlement && !matchSettlementPending){
                if(logFile){fprintf(logFile,"LAN authority child exited; retain round for survivor handoff\n");fflush(logFile);}
                // The surviving battle owns completion. Keep this lobby alive
                // and retrieve the departed authority's read-only receipt.
                resultLock.unlock();
                for(DWORD started=GetTickCount();InterlockedCompareExchange(&lobbyClosing,0,0)==0 && IsWindow(gameWindow) && GetTickCount()-started<300000;){
                    if(runMatchStopEvent){if(WaitForSingleObject(runMatchStopEvent,250)==WAIT_OBJECT_0)break;}
                    else Sleep(250);
                    if(InterlockedCompareExchange(&lobbyClosing,0,0)!=0)break;
                    std::lock_guard<std::mutex> waiting(accountMutex);
                    recoverMatchSettlementLocked();
                    reborn::pvp::Room room={};
                    if(profile.session==lastSettlement || !roomSnapshot(room) || !room.started ||
                       room.id!=activePvPRoom.id || room.started!=activePvPRoom.started)break;
                }
            }
        } else if(profile.mode==3) {
            wchar_t trainSession[128]={};
            GetPrivateProfileStringW(L"Training",L"Session",L"",trainSession,_countof(trainSession),resultPath.c_str());
            if(profile.session==trainSession && GetPrivateProfileIntW(L"Training",L"Complete",0,resultPath.c_str())==1) {
                DWORD trainingId=GetPrivateProfileIntW(L"Training",L"TrainingID",0xffffffffu,resultPath.c_str());
                DWORD score=min(GetPrivateProfileIntW(L"Training",L"Score",0,resultPath.c_str()),1000u);
                DWORD grade=min(GetPrivateProfileIntW(L"Training",L"Grade",0,resultPath.c_str()),4u);
                int idx=trainingCourseIndex(trainingId);
                if(trainingId==(DWORD)profile.scene && idx>=0 && idx<4) {
                    std::lock_guard<std::mutex> trainLock(accountMutex);
                    auto& rec=trainingRecords[idx];
                    if((WORD)grade>rec.grade)rec.grade=(WORD)grade;
                    if(score>0) {
                        DWORD candidate=score;
                        for(int rank=0;rank<3;++rank) {
                            if(candidate>rec.scores[rank]) {
                                DWORD prev=rec.scores[rank];
                                rec.scores[rank]=candidate;
                                candidate=prev;
                            }
                        }
                    }
                    if(characterCreated)saveAccount();
                    if(logFile){fprintf(logFile,"training saved course=%d score=%lu grade=%lu bestGrade=%u\n",idx,score,grade,rec.grade);fflush(logFile);}
                }
            }
            InterlockedExchange(&trainingReturnToHall,1);
        } else if(exitCode==0 && profile.session==session && GetPrivateProfileIntW(L"Result",L"Complete",0,resultPath.c_str())==1) {
            DWORD experience=GetPrivateProfileIntW(L"Result",L"Experience",0,resultPath.c_str());
            DWORD gold=GetPrivateProfileIntW(L"Result",L"Gold",0,resultPath.c_str());
            bool validReward=experience<=10000000 && gold<=10000000;
            if(doubleExperience)experience*=2;
            if(doubleGold)gold*=2;
            if(validReward)commitNativeSettlement(profile,path,experience,gold);
        }
    } else {requestLobbyBattleState(false);MessageBoxW(gameWindow,L"无法启动本地对局。",L"Patrix Reborn",MB_OK|MB_ICONERROR);}
    break;
    }
    requestLobbyBattleState(false);
    std::lock_guard<std::mutex> cleanupLock(accountMutex);
    if(activePvPRoom.id && sharedRoomId==activePvPRoom.id && lockLobby()) {
        auto r=findRoom(sharedRoomId);if(r && r->started==activePvPRoom.started){reborn::pvp::resetReady(*r);r->started=0;++r->generation;}
        bool stopped=r && !r->started && !reborn::pvp::readyMask(*r);sharedLobby.unlock();
        if(logFile){fprintf(logFile,"match room reset=%d room=%lu\n",stopped,activePvPRoom.id);fflush(logFile);}
    }
    // Stopping the room serializes with publication on the broker. A publish
    // between the first lookup and the stop must still be picked up here.
    if(recoverAfterRoomReset)recoverMatchSettlementLocked();
    activePvPRoom={};
    InterlockedExchange(&matchRunning,0); return 0;
}

static void log(const char* direction, WORD code) {
    if (logFile) { fprintf(logFile,"%s %04X\n",direction,code); fflush(logFile); }
}
static void text(void* p, const std::string& value) {
    // Reuse the buffer when refreshing a cached response; never free retail CRT memory.
    char* data = field<char*>(p,4);
    DWORD capacity=field<DWORD>(p,24);
    if (capacity<16 || capacity<value.size()) {
        if (capacity>=16 && data) HeapFree(GetProcessHeap(),0,data);
        capacity=(DWORD)(value.size()+64);
        data=(char*)allocate(capacity+1);
    }
    memcpy(data,value.c_str(),value.size()+1);
    field<char*>(p,4)=data; field<DWORD>(p,20)=(DWORD)value.size(); field<DWORD>(p,24)=capacity;
}
static std::string readText(void* p) {
    DWORD length=field<DWORD>(p,20);
    if(length>4096) return {};
    const char* data=field<DWORD>(p,24)<16?(char*)p+4:field<char*>(p,4);
    return std::string(data,length);
}
static void vector(void* p, BYTE* rows, DWORD count, DWORD stride) {
    field<BYTE*>(p,4)=rows; field<BYTE*>(p,8)=rows+count*stride; field<BYTE*>(p,12)=rows+count*stride;
}
static BYTE* command(WORD code, DWORD table=0x500170) {
    BYTE*& p=responses[code];
    if(!p) { p=allocate(1024); field<BYTE*>(p,0)=va(table); field<WORD>(p,4)=code; }
    return p;
}
static void bindLobbyWindowOnUiThread(HWND window);
static void response(BYTE* p) {
    BYTE* center=field<BYTE*>(va(0x532b70),0);
    if(center) {
        HWND target=field<HWND>(center,789620);
        if(target && IsWindow(target) && !GetDlgItem(target,1003))bindLobbyWindowOnUiThread(target);
        log("response",field<WORD>(p,4));
        PostMessageW(target,field<WORD>(p,4),(WPARAM)p,0);
    }
}
static void player(BYTE* p, bool common=false, bool inRoom=false) {
    field<BYTE*>(p,0)=va(inRoom?0x4fc5b4:common?0x4fc21c:0x4f5aa8);
    field<DWORD>(p,4)=localUserId; text(p+8,characterName); field<WORD>(p,36)=characterSex;
    field<DWORD>(p,40)=avatarId;
    if(common) { text(p+64,"");text(p+120,achievementBitmap(specialState.achievementEarned));text(p+148,achievementBitmap(specialState.achievementUnread));text(p+92,equipmentText());field<DWORD>(p,44)=accountGold;field<DWORD>(p,48)=achievementStars(specialState.achievementEarned);field<DWORD>(p,60)=nativeAccountLevel(accountExperience);field<DWORD>(p,176)=specialState.team;field<DWORD>(p,180)=accountGuideFlags;field<DWORD>(p,188)=specialState.goldSpent; }
    if(common)field<DWORD>(p,184)=specialState.combat.seconds;
    if(inRoom) { text(p+64,""); text(p+96,""); field<DWORD>(p,124)=0;field<DWORD>(p,132)=specialState.team; }
}
static BYTE* freshCommand(WORD code,DWORD table) {
    BYTE* p=allocate(1024);field<BYTE*>(p,0)=va(table);field<WORD>(p,4)=code;return p;
}
static void combatVectors(BYTE* modes,BYTE* weapons,const reborn::CombatHistory& combat) {
    BYTE* rows=allocate(max(size_t(1),combat.modes.size())*32);DWORD index=0;
    for(const auto& entry:combat.modes){BYTE* stat=rows+32*index++;const auto& m=entry.second;
        field<BYTE*>(stat,0)=va(0x4f5e2c);field<DWORD>(stat,4)=entry.first;field<DWORD>(stat,12)=m.wins;field<DWORD>(stat,16)=m.games;field<DWORD>(stat,20)=m.kills;field<DWORD>(stat,24)=m.deaths;}
    vector(modes,rows,index,32);rows=allocate(max(size_t(1),combat.weapons.size())*32);index=0;
    for(const auto& entry:combat.weapons){BYTE* stat=rows+32*index++;const auto& w=entry.second;
        field<BYTE*>(stat,0)=va(0x4f5e3c);field<DWORD>(stat,4)=w.item;field<DWORD>(stat,8)=w.shots;field<DWORD>(stat,12)=w.hits;field<DWORD>(stat,20)=w.kills;field<DWORD>(stat,28)=w.finishers;}
    vector(weapons,rows,index,32);
}
static void syncCombatNative(BYTE* profile) {
    field<DWORD>(profile,184)=specialState.combat.seconds;
    field<DWORD>(profile,196)=specialState.combat.bestWinStreak;
    BYTE modes[16]={},weapons[16]={};combatVectors(modes,weapons,specialState.combat);
    ((void* (__thiscall*)(void*,const void*))va(0x409ed0))(profile+436,modes);
    ((void* (__thiscall*)(void*,const void*))va(0x40a030))(profile+452,weapons);
    HeapFree(GetProcessHeap(),0,field<void*>(modes,4));HeapFree(GetProcessHeap(),0,field<void*>(weapons,4));
}
static void enhanceInventoryRow(BYTE* row,DWORD id) {
    auto item=nativeShopItem(id);if(!item)return;
    if(item->group<=2) {
        std::vector<DWORD> attached;for(const auto& b:specialState.bindings)if(b.second==id && specialActive(b.first) && specialActive(id))attached.push_back(b.first);
        BYTE* ids=allocate(max(size_t(1),attached.size())*4);if(!attached.empty())memcpy(ids,attached.data(),attached.size()*4);vector(row+36,ids,(DWORD)attached.size(),4);
    }else if(item->group==3) {
        auto b=specialState.bindings.find(id);field<DWORD>(row,12)=b!=specialState.bindings.end() && specialActive(id) && specialActive(b->second)?b->second:0;
    }
}
static ULONGLONG chatRoom() {
    if(!hasRoom)return 0;
    if(sharedRoomId) {
        reborn::pvp::Room r={};
        if(roomSnapshot(r))return ((ULONGLONG)r.owner<<32)|r.id;
        return 0;
    }
    return ((ULONGLONG)GetCurrentProcessId()<<32)|0xffffffffu;
}
static void chatFailure() {
    BYTE* p=freshCommand(0x7076,0x500380);field<DWORD>(p,28)=1;
    response(p);
}
static std::wstring readWideText(void* p) {
    DWORD length=field<DWORD>(p,20),capacity=field<DWORD>(p,24);
    if(length>511 || length>capacity)return {};
    const wchar_t* data=capacity<8?(wchar_t*)((BYTE*)p+4):field<wchar_t*>(p,4);
    return data?std::wstring(data,length):std::wstring();
}
static bool specialFindAccount(DWORD,const std::string&,NativeAccountRecord&);
static bool specialAccountOnline(const NativeAccountRecord&);
static DWORD chatTeam(const std::vector<NativeAccountRecord>& accounts,DWORD user) {
    for(const auto& account:accounts)if(account.id==user)return specialEffectiveTeam(account,accounts);return 0;
}
static bool syncLanChatProfile() {
    if(!reborn::lan::configured() || !characterCreated || specialState.blacklist.size()>512 || specialState.friends.size()>512)return false;
    if(!sharedLobby.data){if(!lockLobby())return false;sharedLobby.unlock();}
    reborn::lan::ChatRegistration registration={};registration.peer.id=localUserId;
    registration.peer.avatar=avatarId;registration.peer.experience=accountExperience;registration.peer.sex=characterSex;
    strncpy_s(registration.peer.name,characterName.c_str(),_TRUNCATE);
    for(DWORD id:specialState.blacklist)registration.blocked[registration.blockedCount++]=id;
    static reborn::lan::ChatRegistration previous={};static bool registered=false;
    std::vector<BYTE> reply;
    if(!registered || memcmp(&previous,&registration,sizeof(registration))){
        if(!sharedLobby.networkRequest(reborn::lan::ChatRegister,&registration,sizeof(registration),reply) || reply.size()!=1 || !reply[0])return false;
        previous=registration;registered=true;
    }
    reborn::lan::FriendsRegistration friends={};friends.partner=specialState.partner;friends.partnerKind=specialState.partnerKind;
    for(const auto& entry:specialState.friends)friends.friends[friends.count++]=entry.first;
    static reborn::lan::FriendsRegistration previousFriends={};static DWORD registeredUser=0;
    if(registeredUser==localUserId && !memcmp(&previousFriends,&friends,sizeof(friends)))return true;
    if(!sharedLobby.networkRequest(reborn::lan::FriendsRegister,&friends,sizeof(friends),reply) || reply.size()!=1 || !reply[0])return false;
    previousFriends=friends;registeredUser=localUserId;return true;
}
static bool lanBuddyDirectory(std::vector<reborn::lan::BuddyPeer>& peers) {
    if(!syncLanChatProfile())return false;std::vector<BYTE> reply;
    if(!sharedLobby.networkRequest(reborn::lan::FriendsDirectory,nullptr,0,reply) || reply.size()%sizeof(reborn::lan::BuddyPeer) || reply.size()>64*sizeof(reborn::lan::BuddyPeer))return false;
    peers.resize(reply.size()/sizeof(reborn::lan::BuddyPeer));if(!reply.empty())memcpy(peers.data(),reply.data(),reply.size());
    std::set<DWORD> ids;
    for(const auto& value:peers){const auto& peer=value.peer;
        if(!peer.id || peer.id>=0x80000000u || !ids.insert(peer.id).second || !peer.name[0] || !memchr(peer.name,0,sizeof(peer.name)) || peer.sex>65535 ||
           value.followsYou>1 || value.blockedYou>1 || value.partnerKind>2 || (value.blockedYou && (value.followsYou || value.partnerKind)) ||
           (!value.followsYou && value.partnerKind))return false;
    }
    return true;
}
static bool lanChatDirectory(std::vector<reborn::lan::ChatPeer>& peers) {
    if(!syncLanChatProfile())return false;std::vector<BYTE> reply;
    if(!sharedLobby.networkRequest(reborn::lan::ChatDirectory,nullptr,0,reply) || reply.size()%sizeof(reborn::lan::ChatPeer) || reply.size()>64*sizeof(reborn::lan::ChatPeer))return false;
    peers.resize(reply.size()/sizeof(reborn::lan::ChatPeer));if(!reply.empty())memcpy(peers.data(),reply.data(),reply.size());
    for(const auto& peer:peers)if(!peer.id || !peer.name[0] || !memchr(peer.name,0,sizeof(peer.name)) || peer.sex>65535)return false;
    return true;
}
#ifdef REBORN_PAGE_QA
static unsigned lanWhisperRevision;
#endif
static void refreshLanWhisperTargets() {
#ifdef REBORN_PAGE_QA
    if(GetEnvironmentVariableA("REBORN_PAGE_QA_WHISPER_BASELINE",nullptr,0))return;
#endif
    static DWORD lastRefresh=0;DWORD now=GetTickCount();
    if(!reborn::lan::configured() || !characterCreated || now-lastRefresh<2000)return;lastRefresh=now;
    BYTE* app=field<BYTE*>(va(0x53966c),0);if(!app)return;
    BYTE* target=field<BYTE*>(app+6104,1256);if(!target)return;
    std::vector<reborn::lan::ChatPeer> peers;if(!lanChatDirectory(peers))return;
    static BYTE* previousControl=nullptr;static std::vector<reborn::lan::ChatPeer> previousPeers;
    bool unchanged=previousControl==target && previousPeers.size()==peers.size();
    if(unchanged)for(size_t i=0;i<peers.size();++i)
        if(previousPeers[i].id!=peers[i].id || strcmp(previousPeers[i].name,peers[i].name)){unchanged=false;break;}
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");if(!gui)return;
    auto clear=(void (__thiscall*)(void*))GetProcAddress(gui,"?RemoveAllItems@CDXComboBox@RMDXF@@QAEXXZ");
    auto add=(DWORD (__thiscall*)(void*,const wchar_t*,void*,BYTE))GetProcAddress(gui,"?AddItem@CDXComboBox@RMDXF@@QAEJPB_WPAXF@Z");
    auto selected=(void* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedData@CDXComboBox@RMDXF@@QAEPAXXZ");
    auto choose=(DWORD (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetSelectedByData@CDXComboBox@RMDXF@@QAEJPAX@Z");
    auto item=(BYTE* (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?GetItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@I@Z");
    auto itemData=(void* (__thiscall*)(void*,int))GetProcAddress(gui,"?GetItemData@CDXComboBox@RMDXF@@QAEPAXH@Z");
    if(!clear || !add || !selected || !choose || !item || !itemData)return;
    // Retail can clear the existing combo while confirming a lobby, without
    // replacing its pointer. A directory cache alone misses that reset.
    if(unchanged){unsigned index=0;
        for(const auto& peer:peers)if(peer.id!=localUserId){BYTE* row=item(target,index);
            const wchar_t* label=row?field<const wchar_t*>(row,0):nullptr;
            if(!label || (DWORD)(ULONG_PTR)itemData(target,(int)index)!=peer.id || wcscmp(label,wide(peer.name).c_str())){unchanged=false;break;}
            ++index;}
        if(unchanged && (item(target,index) || ((field<BYTE>(target,56)&0x20)!=0)!=(index!=0)))unchanged=false;
    }
    // Retain an unchanged native list and selection, including an open chooser.
    if(unchanged)return;
    DWORD previous=(DWORD)(ULONG_PTR)selected(target),first=0;clear(target);
    for(const auto& peer:peers)if(peer.id && peer.id!=localUserId && peer.name[0]) {
        DWORD id=peer.id;if(!first)first=id;std::wstring label=wide(peer.name);
        add(target,label.c_str(),(void*)(ULONG_PTR)id,0);
    }
    // Bit 0x20 is the native control's enabled flag; the shipped layout leaves
    // the whisper target selector disabled until social data is available.
    if(first)field<BYTE>(target,56)|=0x20;else field<BYTE>(target,56)&=(BYTE)~0x20;
    DWORD restore=previous;bool found=false;for(const auto& peer:peers)if(peer.id==restore && restore!=localUserId)found=true;
    choose(target,(void*)(ULONG_PTR)(found?restore:first));
    previousControl=target;previousPeers=std::move(peers);
#ifdef REBORN_PAGE_QA
    ++lanWhisperRevision;
#endif
}
static void roomDetail(bool entering=false);
static void emitRoomSystemChat(const std::wstring& body) {
    if(body.empty())return;
    BYTE* p=freshCommand(0x7075,0x4f6c74);
    field<DWORD>(p,8)=0;
    field<DWORD>(p,28)=1;
    field<DWORD>(p,32)=0;
    text(p+36,"AI");
    size_t length=body.size();
    DWORD capacity=(DWORD)max(length,8u);
    wchar_t* copy=(wchar_t*)allocate((capacity+1)*sizeof(wchar_t));
    memcpy(copy,body.c_str(),(length+1)*sizeof(wchar_t));
    field<wchar_t*>(p,68)=copy;field<DWORD>(p,84)=(DWORD)length;field<DWORD>(p,88)=capacity;
    response(p);
}
static bool toggleRoomAutoBot(int explicitValue=-1) {
    if(!hasRoom || InterlockedCompareExchange(&matchRunning,0,0)!=0) {
        emitRoomSystemChat(L"请先进入房间后再切换 AI 自动补位。");
        return false;
    }
    int mode=roomOption("GameMode",0);
    if(!isBotFillMode(mode)) {
        emitRoomSystemChat(L"当前模式不使用 AI 自动补位。");
        return false;
    }
    if(sharedRoomId && sharedSeat!=0) {
        emitRoomSystemChat(L"仅房主可切换房间 AI 自动补位。");
        return false;
    }
    bool next=explicitValue<0?(roomOption("AutoBot",1)==0):(explicitValue!=0);
    roomOptions=withRoomAutoBotOption(roomOptions,next);
    if(sharedRoomId && lockLobby()) {
        auto r=findRoom(sharedRoomId);
        if(r && sharedSeat==0 && !r->started) {
            strncpy_s(r->options,roomOptions.c_str(),_TRUNCATE);
            ++r->generation;
            ++sharedLobby.data->revision;
        }
        sharedLobby.unlock();
    }
    if(logFile){fprintf(logFile,"room AutoBot=%d mode=%d slots=%lu\n",next?1:0,mode,roomSlots);fflush(logFile);}
    roomDetail();
    syncRoomBotMenu();
    emitRoomSystemChat(roomBotSummaryText());
    return true;
}
static bool handleRoomBotChatCommand(const std::wstring& raw) {
    size_t b=0,e=raw.size();
    while(b<e && (raw[b]==L' ' || raw[b]==L'\t'))++b;
    while(e>b && (raw[e-1]==L' ' || raw[e-1]==L'\t'))--e;
    if(b>=e || raw[b]!=L'/')return false;
    std::wstring cmd;
    for(size_t i=b;i<e;++i) {
        wchar_t c=raw[i];
        if(c>=L'A' && c<=L'Z')c=(wchar_t)(c-L'A'+L'a');
        cmd.push_back(c);
    }
    if(cmd==L"/ai" || cmd==L"/bot") { toggleRoomAutoBot(-1); return true; }
    if(cmd==L"/ai on" || cmd==L"/ai 1" || cmd==L"/bot on" || cmd==L"/bot 1") { toggleRoomAutoBot(1); return true; }
    if(cmd==L"/ai off" || cmd==L"/ai 0" || cmd==L"/bot off" || cmd==L"/bot 0") { toggleRoomAutoBot(0); return true; }
    return false;
}
static void broadcastChat(BYTE* cmd) {
    DWORD channel=field<DWORD>(cmd,28);
    std::wstring body=readWideText(cmd+64);
    if(handleRoomBotChatCommand(body))return;
#ifdef REBORN_PAGE_QA
    fprintf(logFile,"CHAT send channel=%lu target=%lu bodyLength=%u\n",channel,field<DWORD>(cmd,32),(unsigned)body.size());fflush(logFile);
#endif
    if(!characterCreated || !chatAvailable || body.empty() || body.find(L'\0')!=std::wstring::npos ||
       !(channel==0 || channel==1 || channel==4 || channel==5 || channel==8)) {chatFailure();return;}
    reborn::chat::Message message={};
    message.pid=GetCurrentProcessId();message.sender=localUserId;
    message.target=field<DWORD>(cmd,32);message.channel=channel;message.room=chatRoom();
    if((channel==1 && !message.room) || (channel==4 && !message.target)){chatFailure();return;}
    if(channel==4 && !reborn::lan::configured()) {
        NativeAccountRecord target;
        if(message.target==localUserId || !specialFindAccount(message.target,{},target) || !specialAccountOnline(target) ||
           specialState.blacklist.count(message.target) || target.special.blacklist.count(localUserId)){chatFailure();return;}
    }
    if(channel==8){if(reborn::lan::configured())nativeLanTeamSync(false,true);message.room=reborn::lan::configured()?specialState.team:chatTeam(specialAccounts(),localUserId);if(!message.room){chatFailure();return;}}
    strncpy_s(message.name,characterName.c_str(),_TRUNCATE);
    wcsncpy_s(message.body,body.c_str(),_TRUNCATE);
    if(reborn::lan::configured()) {
        std::vector<BYTE> reply;
        if(!syncLanChatProfile()){chatFailure();return;}
        DWORD operation=channel==8?reborn::lan::TeamChatSend:channel==1?reborn::lan::RoomChatSend:reborn::lan::SocialChatSend;
        if(channel!=1 && channel!=8)message.room=0;
        if(!sharedLobby.networkRequest(operation,&message,sizeof(message),reply) || reply.size()!=1 || !reply[0])chatFailure();
    }else if(!localChat.publish(message))chatFailure();
}
static void receiveChat() {
    if(!characterCreated || !chatAvailable)return;
    refreshLanWhisperTargets();
    if(reborn::lan::configured())nativeLanTeamChannel();
    std::vector<reborn::chat::Message> messages;
    if(reborn::lan::configured()) {
        static DWORD lastPoll=0;DWORD now=GetTickCount();if(now-lastPoll<250)return;lastPoll=now;
        if(!syncLanChatProfile())return;
        for(DWORD operation:{reborn::lan::RoomChatPoll,reborn::lan::SocialChatPoll,reborn::lan::TeamChatPoll}){
            std::vector<BYTE> reply;
            if(!sharedLobby.networkRequest(operation,nullptr,0,reply) || reply.size()%sizeof(reborn::chat::Message) || reply.size()>128*sizeof(reborn::chat::Message))continue;
            size_t offset=messages.size();messages.resize(offset+reply.size()/sizeof(reborn::chat::Message));
            if(!reply.empty())memcpy(messages.data()+offset,reply.data(),reply.size());
        }
    }else messages=localChat.receive(GetCurrentProcessId(),localUserId,chatRoom(),specialState.team);
    for(const auto& message:messages) {
        if(!memchr(message.name,0,sizeof(message.name)) || message.body[_countof(message.body)-1])continue;
        if(specialState.blacklist.count(message.sender))continue;
        if(message.channel==8 && !reborn::lan::configured()){auto accounts=specialAccounts();DWORD team=chatTeam(accounts,localUserId);if(!team || message.room!=team || chatTeam(accounts,message.sender)!=team)continue;}
        // CCmdLgsBroadcastMessage: sender +8, channel +28, target +32,
        // MSVC71 string +36, wstring +64. Never share CRT-owned pointers.
        BYTE* p=freshCommand(0x7075,0x4f6c74);
        field<DWORD>(p,8)=message.sender;field<DWORD>(p,28)=message.channel;field<DWORD>(p,32)=message.target;
        text(p+36,message.name);
        size_t length=wcslen(message.body);
        DWORD capacity=(DWORD)max(length,8u);
        wchar_t* body=(wchar_t*)allocate((capacity+1)*sizeof(wchar_t));
        memcpy(body,message.body,(length+1)*sizeof(wchar_t));
        field<wchar_t*>(p,68)=body;field<DWORD>(p,84)=(DWORD)length;field<DWORD>(p,88)=capacity;
        response(p);
    }
}
static void shopCatalog() {
    bool first=responses.find(0x7022)==responses.end();
    BYTE* p=command(0x7022,0x500924);
    if(first) {
        ((void (__thiscall*)(void*))va(0x4b1960))(p);
        for(const auto& item:nativeShopItems) {
            DWORD key=item.id;
            DWORD method=item.group<=2?0x4b1da0:item.group==3?0x4b22e0:0x4b2800;
            BYTE* entry=((BYTE* (__thiscall*)(void*,DWORD*))va(method))(p+(item.group<=2?28:item.group==3?40:52),&key);
            if(item.group<=2) {
                field<DWORD>(entry,4)=key;field<DWORD>(entry,8)=item.shopVisible?0:1;field<DWORD>(entry,12)=nativeAchievementWeaponKind(key);
                field<DWORD>(entry,28)=item.goldPrice;field<DWORD>(entry,32)=0;
                field<DWORD>(entry,36)=9999;field<DWORD>(entry,44)=100;field<DWORD>(entry,48)=4;field<DWORD>(entry,52)=item.grade;
            } else {
                field<DWORD>(entry,4)=item.goldPrice;field<DWORD>(entry,8)=0;
                field<DWORD>(entry,12)=9999;field<DWORD>(entry,16)=key;field<DWORD>(entry,20)=(item.shopVisible?0:1)|(item.group==4?specialFlags(key):0);
                if(item.group==3){field<DWORD>(entry,20)|=0x40;field<DWORD>(entry,24)=enhanceMask(key);}
            }
        }
        if(logFile) { fprintf(logFile,"retail catalog items=%u\n",(unsigned)_countof(nativeShopItems));fflush(logFile); }
    }
    response(p);
}
static void loginCharacter() {
    bool first=responses.find(0x7018)==responses.end();
    BYTE* p=command(0x7018,0x500804);
    if(first)((void (__thiscall*)(void*))va(0x4add40))(p);
    player(p+28,true);text(p+240,"");
    field<DWORD>(p,224)=specialState.combat.bestWinStreak;
    field<DWORD>(p,228)=accountExperience;field<DWORD>(p,232)=accountGold;field<DWORD>(p,236)=nativeAccountLevel(accountExperience);
    combatVectors(p+272,p+288,specialState.combat);
    for(int group=2;group<=4;++group) {
        DWORD count=0,stride=group==2?52:20;
        for(DWORD id:ownedItems) { auto item=nativeShopItem(id);if(item && specialActive(id) && (group==2?item->group<=2:item->group==group))++count; }
        BYTE* rows=allocate((count?count:1)*stride);DWORD index=0;
        for(DWORD id:ownedItems) {
            auto item=nativeShopItem(id);if(!item || !specialActive(id) || !(group==2?item->group<=2:item->group==group))continue;
            BYTE* row=rows+index++*stride;
            field<BYTE*>(row,0)=va(group==2?0x4f5ef4:group==3?0x4f5a78:0x4f5a88);
            field<DWORD>(row,4)=id;
            if(group==2) {field<DWORD>(row,8)=100;field<DWORD>(row,12)=id;field<DWORD>(row,32)=specialMinutes(id);}
            else if(group==3) {field<DWORD>(row,8)=id;field<DWORD>(row,16)=specialMinutes(id);}
            else specialSysInventoryRow(row,id);
            enhanceInventoryRow(row,id);
        }
        vector(p+(group==2?304:group==3?320:336),rows,count,stride);
    }
    response(p);
}
static void purchase(BYTE* cmd) {
    WORD group=field<WORD>(cmd,28);DWORD id=field<DWORD>(cmd,32);
    auto item=nativeShopItem(id);bool inserted=false;
    // Retail 00466320 sends Arms=1, Raiment=2. The catalog's local
    // item kinds are clothing=1, weapons=2; these are different enums.
    WORD retailGroup=item?(item->group<=2?WORD(3-item->group):WORD(item->group)):0;
    bool ok=characterCreated && item && retailGroup==group;
    DWORD error=1,beforeGold=accountGold,beforeSpent=specialState.goldSpent;
    auto beforeExpiry=specialState.expires;
    DWORD beforeCount=itemCounts.count(id)?itemCounts.at(id):0;
    if(ok && ((group!=4 && specialActive(id)) || (group==4 && beforeCount>=1000000)))ok=false;
    if(ok && accountGold<item->goldPrice){ok=false;error=32545;}
    if(ok) {
        inserted=ownedItems.insert(id).second;
        specialState.expires.erase(id);
        accountGold-=item->goldPrice;
        recordGoldSpend(item->goldPrice);
        if(group==4)itemCounts[id]=beforeCount+1;
        ok=saveAccount();
        if(!ok) {
            accountGold=beforeGold;
            specialState.goldSpent=beforeSpent;
            specialState.expires=beforeExpiry;
            if(inserted)ownedItems.erase(id);
            if(group==4){if(beforeCount)itemCounts[id]=beforeCount;else itemCounts.erase(id);}
        }
    }
    BYTE* p=freshCommand(ok?0x7025:0x7024,ok?0x500200:0x5001f0);
    if(ok) {
        field<WORD>(p,28)=group;field<DWORD>(p,32)=id;field<DWORD>(p,36)=id;
        field<DWORD>(p,40)=group<=2?100:group==4?itemCounts.at(id):0;
        field<DWORD>(p,44)=specialMinutes(id);field<DWORD>(p,48)=accountGold;
    } else field<DWORD>(p,28)=error;
    if(logFile) {fprintf(logFile,"purchase id=%lu group=%u ok=%d new=%d price=%lu gold=%lu error=%lu\n",id,group,ok,inserted,item?item->goldPrice:0,accountGold,ok?0:error);fflush(logFile);}
    response(p);
}
#include "native_special_backend.h"
#include "native_team_backend.h"
#include "native_achievement_backend.h"
#include "native_achievement_layout.h"
static void checkCombatAchievements() {
    BYTE* app=field<BYTE*>(va(0x53966c),0);
    if(app)((void (__thiscall*)(void*))va(0x4107f0))(app+8344);
}
#include "native_player_details.h"
#include "native_mail_backend.h"
static void setupEquipment(BYTE* cmd) {
    DWORD id=field<DWORD>(cmd,28),old=field<DWORD>(cmd,32);
    DWORD before[6];memcpy(before,equippedItems,sizeof(before));
    auto item=nativeShopItem(id);bool ok=false;
    if(characterCreated && id && item && item->group==2 && specialActive(id)) {
        int slot=(int)(id/10000000)-21;
        if(slot>=0 && slot<6 && (!old || equippedItems[slot]==old || equippedItems[slot]==id)) {equippedItems[slot]=id;ok=true;}
    } else if(characterCreated && !id && old) {
        for(int i=0;i<6;++i)if(equippedItems[i]==old) {equippedItems[i]=0;ok=true;}
    }
    if(ok)ok=saveAccount();
    if(!ok)memcpy(equippedItems,before,sizeof(before));
    BYTE* p=freshCommand(ok?0x7054:0x7053,ok?0x500360:0x500350);
    if(ok)text(p+28,equipmentText());else {field<DWORD>(p,28)=id;field<DWORD>(p,32)=old;}
    if(logFile) {fprintf(logFile,"equip new=%lu old=%lu ok=%d loadout=%s\n",id,old,ok,equipmentText().c_str());fflush(logFile);}
    response(p);
}
static void lobbyList() {
    BYTE* p=command(0x2012,0x500874);
    BYTE* rows=field<BYTE*>(p,32);
    if(!rows) { rows=allocate(272); vector(p+28,rows,2,136); }
    for(int i=0;i<2;++i) {
        BYTE* row=rows+136*i;
        field<BYTE*>(row,0)=va(0x4f5a98); field<WORD>(row,4)=(WORD)(i+1);
        text(row+8,i?"Training":"Patrix Reborn"); text(row+36,"MinLevel=0|MaxLevel=9999999");
        text(row+64,""); text(row+92,""); field<DWORD>(row,120)=1;
        field<DWORD>(row,124)=100; field<DWORD>(row,128)=(DWORD)i;
    }
    response(p);
}
static void fillRoom(BYTE* room,const reborn::pvp::Room* shared=nullptr) {
    field<BYTE*>(room,0)=va(0x4f6b0c); field<DWORD>(room,4)=shared?shared->id:1;
    // Native CGameInfo uses an occupied-seat bitset, not the member count.
    field<DWORD>(room,8)=shared?shared->slots:roomSlots; field<DWORD>(room,12)=shared?reborn::pvp::occupied(*shared):1;
    // CGameInfo orders parameter string first, then room name and password.
    text(room+16,shared?shared->options:roomOptions); text(room+44,shared?shared->name:roomName); text(room+72,shared?shared->password:roomPassword);
    field<DWORD>(room,100)=shared?shared->members[reborn::pvp::hostSeat(*shared)].id:localUserId;
    field<DWORD>(room,104)=shared?reborn::pvp::readyMask(*shared):1;
    field<DWORD>(room,108)=0;
}
static void onlinePlayerList() {
    auto accounts=specialAccounts();std::vector<const NativeAccountRecord*> online;
    for(const auto& account:accounts)if(specialAccountOnline(account))online.push_back(&account);
    std::vector<reborn::pvp::Member> remote;reborn::pvp::Room room={};
    if(reborn::lan::configured() && roomSnapshot(room))for(const auto& member:room.members)if(member.pid){bool found=false;for(const auto* account:online)if(account->id==member.id)found=true;if(!found)remote.push_back(member);}
    size_t count=online.size()+remote.size();
    BYTE* p=command(0x2018,0x5008a4);
    static BYTE* rows=nullptr;static size_t capacity=0;
    if(capacity<count){capacity=count;rows=allocate(capacity*56);}
    for(size_t i=0;i<online.size();++i) {
        BYTE* row=rows+i*56;const auto& account=*online[i];
        field<BYTE*>(row,0)=va(0x4fc27c);field<DWORD>(row,4)=account.id;text(row+8,account.name);
        field<WORD>(row,36)=account.sex;field<DWORD>(row,40)=account.id==localUserId?avatarId:account.avatar;
    }
    for(size_t i=0;i<remote.size();++i){const auto& member=remote[i];BYTE* row=rows+(online.size()+i)*56;field<BYTE*>(row,0)=va(0x4fc27c);field<DWORD>(row,4)=member.id;text(row+8,member.name);field<WORD>(row,36)=member.sex;field<DWORD>(row,40)=member.avatar;}
    vector(p+28,rows,(DWORD)count,56);response(p);
}
static void roomDetail(bool entering) {
    reborn::pvp::Room r={};bool shared=roomSnapshot(r);if(shared)adoptRoom(r);
    // Full room refreshes update cards but retain native 3D model entries.
    // Deliver departures before replacing the roster so retail can remove them.
    auto previous=responses.find(0x2062);
    if(shared && previous!=responses.end() && field<DWORD>(previous->second,32)==r.id) {
        BYTE* begin=field<BYTE*>(previous->second,144);BYTE* end=field<BYTE*>(previous->second,148);
        for(BYTE* row=begin;row && row<end;row+=136) {
            DWORD id=field<DWORD>(row,4),oldSeat=field<DWORD>(row,124);bool sameSeat=false;
            for(int i=0;i<reborn::maxPvpPlayers;++i)if(r.members[i].pid && r.members[i].id==id && (DWORD)i==oldSeat){sameSeat=true;break;}
            if(!sameSeat && id!=localUserId) {
                BYTE* left=freshCommand(0x2064,0x500170);field<DWORD>(left,28)=id;response(left);
                if(logFile){fprintf(logFile,"ROOM departure id=%lu oldSeat=%lu before roster refresh\n",id,oldSeat);fflush(logFile);}
            }
        }
    }
    // Native room CompareInfo still validates against the lobby's CPlayer vector.
    // Deliver it first: the following room response restores the room UI binding.
    onlinePlayerList();
    BYTE* p=command(0x2062,0x5008c4); fillRoom(p+28,shared?&r:nullptr);
    BYTE* row=field<BYTE*>(p,144);
    if(!row)row=allocate(reborn::maxPvpPlayers*136);
    DWORD memberCount=0;
    if(shared){for(const auto& member:r.members)if(member.pid)++memberCount;}else memberCount=1;
    vector(p+140,row,memberCount,136);
    if(shared) {
        auto accounts=specialAccounts();
        const bool lanMode=reborn::lan::configured();
        DWORD index=0;for(int i=0;i<reborn::maxPvpPlayers;++i){if(!r.members[i].pid)continue;BYTE* item=row+index++*136;player(item,false,true);const auto& m=r.members[i];field<DWORD>(item,4)=m.id;text(item+8,m.name);field<WORD>(item,36)=m.sex;field<DWORD>(item,40)=m.avatar;field<DWORD>(item,124)=i;
            DWORD teamId=0;
            if(lanMode) {
                if(m.id==localUserId)teamId=specialState.team;
                else if(m.id){reborn::lan::PlayerProfile remote={};bool online=false;if(lookupNativeLanProfile(m.id,remote,online) && remote.team)teamId=remote.team;}
            }
            if(!teamId)for(const auto& account:accounts)if(account.id==m.id){teamId=specialEffectiveTeam(account,accounts);break;}
            field<DWORD>(item,132)=teamId;
        }
    } else player(row,false,true);
    response(p);
    if(shared){BYTE* ready=command(0x2073);field<DWORD>(ready,28)=reborn::pvp::readyMask(r);response(ready);}
    if(shared && entering) {
#ifdef REBORN_LOCAL_PVP_QA
        char legacy[8]={};if(GetEnvironmentVariableA("REBORN_QA_LEGACY_ROOM_ENTRY",legacy,sizeof(legacy)))return;
#endif
        // First 0x2062 calls ChangeScene(4), which leaves CRMSceneManager+0x14
        // (currentScene) null until the next frame constructs Scene 4. Defer the
        // follow-up refresh until updateLocal() sees Scene 4 active so Game.exe
        // 0x004520F9 never dereferences a null currentScene pointer.
        pendingRoomEntryRefresh=true;
        pendingRoomEntryAt=GetTickCount();
        if(logFile){fprintf(logFile,"ROOM entry queued independent refresh room=%lu members=%lu\n",r.id,memberCount);fflush(logFile);}
    }
    syncRoomBotMenu();
}
static void roomList() {
    BYTE* p=command(0x2014,0x500884);
    BYTE* row=field<BYTE*>(p,32);
    if(!row)row=allocate(17*112);DWORD count=0;
    if(lockLobby()){for(const auto& r:sharedLobby.data->rooms)if(r.id){fillRoom(row+count*112,&r);++count;}sharedLobby.unlock();}
    if(hasRoom && !sharedRoomId){fillRoom(row+count*112);++count;}
    vector(p+28,row,count,112);response(p);
}
#ifdef REBORN_LOCAL_PVP_QA
extern "C" __declspec(dllexport) BYTE* __cdecl RebornProbeRoomResponse() {
    auto found=responses.find(0x2014);return found==responses.end()?nullptr:found->second;
}
extern "C" __declspec(dllexport) BYTE* __cdecl RebornProbeRoomDetail() {
    auto found=responses.find(0x2062);return found==responses.end()?nullptr:found->second;
}
#endif
static int __fastcall sendLocal(BYTE*,void*,BYTE*);
static void ensureNativePlayerCache() {
    // Retail 0x4511D0 binds this on 0x2018 / 0x2035 / room exit. Offline
    // scene changes may precede that response; the room panel's OnEnter
    // (0x42E39D) unconditionally dereferences it. Use the native profile's
    // constructed player vector, preserving any already active list.
    BYTE* app=field<BYTE*>(va(0x53966c),0);
    BYTE* profile=field<BYTE*>(va(0x539670),0);
    if(app && profile && !field<BYTE*>(app,7824))field<BYTE*>(app,7824)=profile+516;
}
static int __fastcall connectLocal(BYTE* self,void*,const char*,int) {
    ensureNativePlayerCache();
    field<DWORD>(self,4)=0x7fff0001; field<BYTE>(self,263192)=1; return 1;
}
static void specialUiTick();
static int __fastcall updateLocal(BYTE*,void*,int) {
    if(InterlockedCompareExchange(&lobbyClosing,0,0)!=0)return 1;
    ensureNativePlayerCache();
    {
        BYTE* center=field<BYTE*>(va(0x532b70),0);
        HWND target=center?field<HWND>(center,789620):nullptr;
        if(!target || !IsWindow(target))target=gameWindow;
        if(target)bindLobbyWindowOnUiThread(target);
    }
    {std::lock_guard<std::mutex> lock(accountMutex);
        static DWORD lastRecovery=0;DWORD now=GetTickCount();
        if(matchSettlementPending && !matchRunning && now-lastRecovery>=1000){lastRecovery=now;recoverMatchSettlementLocked();}
        receiveChat();specialExpiryTick();specialTeamTick();specialSocialTick();syncNativeLanMail();syncNativeLanProfile();}
    static DWORD lastLanPoll=0,lastLanHeartbeat=0;DWORD now=GetTickCount();bool network=reborn::lan::configured();
    if(network && sharedLobby.data && now-lastLanHeartbeat>=2000){lastLanHeartbeat=now;std::lock_guard<std::mutex> lock(accountMutex);if(lockLobby())sharedLobby.unlock();}
    if(sharedRoomId && (!network || now-lastLanPoll>=100) && !InterlockedCompareExchange(&matchRunning,0,0)) {
        lastLanPoll=now;
        std::lock_guard<std::mutex> lock(accountMutex);reborn::pvp::Room r={};
        if(roomSnapshot(r)) {
            BYTE* curScene=activeNativeScene();
            if(pendingRoomEntryRefresh && curScene && (field<DWORD>(curScene,4)==4 || now-pendingRoomEntryAt>=2000)) {
                pendingRoomEntryRefresh=false;
                roomDetail(false);
            } else if(r.generation!=seenRoomGeneration && curScene) {
                int prevBot=roomOption("AutoBot",1);
                int nextBot=roomOptionFrom(r.options,"AutoBot",1);
                roomDetail();
                if(sharedSeat>0 && prevBot!=nextBot && isBotFillMode(roomOption("GameMode",0)))emitRoomSystemChat(roomBotSummaryText());
            }
            if(r.started && r.started!=launchedRound && reborn::pvp::allReady(r) && InterlockedCompareExchange(&matchRunning,1,0)==0) {
                activePvPRoom=r;adoptRoom(r);launchedRound=r.started;
                HANDLE thread=CreateThread(nullptr,0,runMatch,nullptr,0,nullptr);if(thread)CloseHandle(thread);else InterlockedExchange(&matchRunning,0);
            }
        } else {sharedRoomId=0;hasRoom=false;pendingRoomEntryRefresh=false;BYTE* p=freshCommand(0x2064,0x500170);field<DWORD>(p,28)=localUserId;response(p);}
    }
    if(!InterlockedCompareExchange(&matchRunning,0,0) && InterlockedExchange(&trainingReturnToHall,0)) {
        BYTE* app=field<BYTE*>(va(0x53966c),0);
        {
            std::lock_guard<std::mutex> lock(accountMutex);
            hasRoom=false;
            if(app)field<BYTE>(app,0x26fc)=0;
        }
        // Retail's training hall is popup 41. Its own Enter requests and
        // displays records, its Cancel implements the explicit exit to lobby.
        auto manager=*(BYTE* (__cdecl**)())va(0x4f4a10);
        auto control=*(BYTE* (__thiscall**)(void*,long))va(0x4f49d4);
        auto pop=*(DWORD (__thiscall**)(void*,void*,bool,void*))va(0x4f4a0c);
        BYTE* gui=manager();BYTE* panel=gui?control(gui+0x4c,41):nullptr;
        if(app && panel) {
            *va(0x539668)=1;
            if(logFile){fprintf(logFile,"Training exit -> course selection\n");fflush(logFile);}
            BYTE** first=field<BYTE**>(gui,0x20c);BYTE** end=field<BYTE**>(gui,0x210);
            if(first && end>first && end[-1]==panel) ((void (__thiscall*)(void*))va(0x4828e0))(app+0x2688);
            else pop(gui,panel,true,nullptr);
        }
    }
    bool settled=InterlockedExchange(&settlementReady,0)!=0;
    if(settled) {
        std::lock_guard<std::mutex> lock(accountMutex);
        BYTE* profile=field<BYTE*>(va(0x539670),0);BYTE* app=field<BYTE*>(va(0x53966c),0);
        if(profile && app) {
            syncCombatNative(profile);
            field<DWORD>(profile,44)=accountGold;field<DWORD>(profile,60)=nativeAccountLevel(accountExperience);
            field<DWORD>(profile,200)=accountExperience;field<DWORD>(profile,204)=accountGold;field<DWORD>(profile,208)=nativeAccountLevel(accountExperience);
            ((void (__thiscall*)(void*))va(0x457140))(app+8844);
            BYTE* p=freshCommand(0x2073,0x500170);field<DWORD>(p,28)=0;response(p);
        }
    }
    {std::lock_guard<std::mutex> lock(accountMutex);syncAchievementBits();}
    if(settled)checkCombatAchievements();
    progressAchievementTick();
    specialUiTick();
    return 1;
}
static int __fastcall sendLocal(BYTE*,void*,BYTE* cmd) {
    std::lock_guard<std::mutex> lock(accountMutex);
    reborn::StoreGate storeGate(root);if(!storeGate || !specialRecoverTeamTransfer())return 0;
    specialSyncTeamState();
    ensureNativePlayerCache();
    WORD code=field<WORD>(cmd,4); log("request",code);
    if(code!=0x7011 && code!=0x4013 && code!=0x4014 && characterCreated){DWORD oldTeam=specialState.team;specialRefreshTeam();if(reborn::lan::configured())nativeLanTeamSync(true);else if(oldTeam && !specialState.team)specialTeamLeftResponse();}
    switch(code) {
    case 0x7055: verifyAchievement(field<DWORD>(cmd,28));break;
    case 0x7057: readAchievement(field<DWORD>(cmd,28));break;
    case 0x7075: broadcastChat(cmd);break;
    case 0x7011: {
        if(reborn::lan::configured()){
            if(!lockLobby()){BYTE* fail=freshCommand(0x7111,0x500180);field<DWORD>(fail,28)=1;text(fail+32,ansi(L"局域网连接失败，请检查房主地址、端口和双方版本，然后重新启动。"));response(fail);break;}
            sharedLobby.unlock();
        }
        if(!loadAccount(readText(cmd+28))) {
            // Original login callback receives CCmdLgsLoginFail (0x7111).
            BYTE* fail=freshCommand(0x7111,0x500180);field<DWORD>(fail,28)=1;
            text(fail+32,ansi(L"该账号正在其他窗口使用，或存档暂时不可用。请使用另一账号，或先退出原窗口。"));response(fail);break;
        }
        BYTE* p=command(0x7012);text(p+28,"local");response(p);break;
    }
    case 0x7015: {
        BYTE* p=command(0x7016,0x5007f4); BYTE* row=field<BYTE*>(p,32);
        if(!row) { row=allocate(56); vector(p+28,row,1,56); }
        player(row); vector(p+28,row,characterCreated?1:0,56); response(p); break;
    }
    case 0x7017: {
        loginCharacter();shopCatalog();lobbyList();
        if(reborn::lan::configured() && lockLobby()){
            for(const auto& room:sharedLobby.data->rooms)if(room.id)for(DWORD seat=0;seat<reborn::maxPvpPlayers;++seat)
                if(room.members[seat].pid==reborn::pvp::participantId() && room.members[seat].id==localUserId){
                    sharedRoomId=room.id;sharedSeat=seat;launchedRound=0;adoptRoom(room);resumeExistingMatch=room.started!=0;
                }
            sharedLobby.unlock();if(sharedRoomId)roomDetail();
        }
        break;
    }
    case 0x701a: {
        std::string proposed=readText(cmd+36);
        if(proposed.empty() || proposed.size()>24 || proposed.find_first_of("\r\n=")!=std::string::npos) { BYTE* fail=command(0x701c,0x5001c0); field<DWORD>(fail,28)=1; response(fail); break; }
        // Commit the welcome balance with the first successful character save.
        // Existing accounts and repeated create requests never receive it again.
        if(!createAccountCharacter(proposed,field<WORD>(cmd,64),field<DWORD>(cmd,68))) { MessageBoxW(gameWindow,L"角色存档保存失败，请检查 RebornData 目录。",L"Patrix Reborn",MB_OK|MB_ICONERROR); break; }
        loginCharacter();shopCatalog();lobbyList();break;
    }
    case 0x7021: shopCatalog();break;
    case 0x7023: purchase(cmd);break;
    case 0x703b: specialUse(field<DWORD>(cmd,28));break;
    case 0x7033: {
        // CEnhanceUI stores the source improve instance first, target second.
        if(!specialEnhance(field<DWORD>(cmd,32),field<DWORD>(cmd,28))){BYTE* fail=freshCommand(0x7034,0x500270);response(fail);}break;
    }
    case 0x7026: specialSendGift(cmd);break;
    case 0x4011: specialMailList();break;
    case 0x4021: {
        if(!specialClaim(field<DWORD>(cmd,28))){specialMailList();specialSay(L"领取未完成：礼物已领取、库存已满或存档暂时无法写入，未重复发放。");}
        break;
    }
    case 0x4024: {
        bool sent=field<DWORD>(cmd+36,20)<=48 && field<DWORD>(cmd+64,20)<=128 && field<DWORD>(cmd+92,20)<=4096 &&
            specialSendMail(readText(cmd+36),readText(cmd+64),readText(cmd+92));
        if(!sent)specialSay(L"邮件未发送：请检查收件人、黑名单、长度和存档；未产生扣费或附件。");break;
    }
    case 0x4013: if(!specialMailStatus(field<DWORD>(cmd,28),true)){specialMailList();specialSay(L"邮件删除未保存，已刷新收件箱，请重试。");}break;
    case 0x4014: if(!specialMailStatus(field<DWORD>(cmd,28),false)){specialMailList();specialSay(L"邮件已读状态未保存，已刷新收件箱，请重试。");}break;
    case 0x7041: specialBuddyList();break;
    case 0x2021: case 0x2024: playerDetail(field<DWORD>(cmd,28));break;
    case 0x7044: if(!specialFriend(field<DWORD>(cmd,28))){specialBuddyList();specialSay(L"添加失败：请检查角色、好友数量及黑名单，不能添加自己。");}break;
    case 0x7046: if(!specialRemoveFriend(field<DWORD>(cmd,28))){specialBuddyList();specialSay(L"好友删除失败，存档未修改。");}break;
    case 0x7047: if(!specialRemoveFriend(field<DWORD>(cmd,28),true)){specialBuddyList();specialSay(L"加入黑名单失败，存档未修改。");}break;
    case 0x7048: if(!specialUnblock(field<DWORD>(cmd,28))){specialBuddyList();specialSay(L"移出黑名单失败，存档未修改。");}break;
    case 0x7073: specialTeamRank(field<int>(cmd,28),field<DWORD>(cmd,32),field<DWORD>(cmd,36),field<DWORD>(cmd,40));break;
    case 0x70b4: if(!specialChoosePartner(field<DWORD>(cmd,28),field<DWORD>(cmd,32))){specialBuddyList();specialSay(L"请选择双方已添加的好友及有效关系，黑名单角色不能成为密友。");}break;
    case 0x70b2: if(!specialClearPartner(field<DWORD>(cmd,28))){specialBuddyList();specialSay(L"密友解除失败，存档未修改。");}break;
    case 0x7091: {
        if(!specialCreateTeam(readText(cmd+28))){BYTE* fail=freshCommand(0x7093,0x5003e0);field<DWORD>(fail,28)=32593;response(fail);specialSay(L"创建未完成：请检查创建徽章、重名和现有战队。徽章未扣除。");}break;
    }
    case 0x7094: if(!specialLeaveTeam(true))specialSay(L"解散失败：需要队长权限且存档可写。");break;
    case 0x7096:
        if(field<DWORD>(cmd,32)!=specialState.team || !specialInviteTeam(field<DWORD>(cmd,28))) {
            BYTE* fail=freshCommand(0x7097,0x500400);field<DWORD>(fail,28)=32660;response(fail);specialSay(L"邀请未发送：请确认队长权限、目标角色及其战队状态。");
        }break;
    case 0x7098: if(!specialJoinTeam(field<DWORD>(cmd,28))){BYTE* fail=freshCommand(0x7099,0x500410);field<DWORD>(fail,28)=32660;response(fail);specialSay(L"加入未完成：邀请已失效、战队已满或已有战队。");}break;
    case 0x709a: specialRejectTeam();break;
    case 0x709c: if(field<DWORD>(cmd,28)!=localUserId || !specialLeaveTeam(false))specialSay(L"退出未完成；队长请先解散战队。");break;
    case 0x709d: if(field<DWORD>(cmd,32)!=localUserId || !specialKickTeam(field<DWORD>(cmd,28)))specialSay(L"移除成员未完成：请检查队长权限和成员状态。");break;
    case 0x709e: if(field<DWORD>(cmd,36)!=localUserId || !specialInstateTeam(field<DWORD>(cmd,28),field<DWORD>(cmd,32)))specialSay(L"任职未完成：需要队长权限、有效成员及可写存档。");break;
    case 0x70a8: if(!specialTeamMessage(readText(cmd+28)))specialSay(L"公告未保存：需要队长权限，长度不超过 200 字节。");break;
    case 0x70a3: specialTeamDetail(field<DWORD>(cmd,28));break;
    case 0x70a1: {
        if(reborn::lan::configured()){
            auto teams=nativeLanTeams();BYTE* p=freshCommand(0x70a2,0x500854);BYTE* rows=allocate(max(size_t(1),teams.size())*44);
            for(size_t i=0;i<teams.size();++i)specialTeamBase(rows+44*i,nativeLanTeamOwner(teams[i]));vector(p+28,rows,(DWORD)teams.size(),44);response(p);break;
        }
        auto accounts=specialAccounts();std::vector<NativeAccountRecord> teams;
        auto totals=specialTeamTotals(accounts);
        for(const auto& r:accounts)if(r.special.team && r.special.teamOwner==r.id)teams.push_back(r);
        BYTE* p=freshCommand(0x70a2,0x500854);BYTE* rows=allocate(max(size_t(1),teams.size())*44);
        for(size_t i=0;i<teams.size();++i)specialTeamBase(rows+44*i,teams[i],totals[teams[i].special.team].points);vector(p+28,rows,(DWORD)teams.size(),44);response(p);break;
    }
    case 0x70a6: {
        if(!specialUpdateIcon(field<DWORD>(cmd,28),field<DWORD>(cmd,32),readText(cmd+36)))specialSay(L"徽章未更新：需要队长权限、修改徽章及不超过 32×32、4 KB 的 PNG/JPG 图片。");break;
    }
    case 0x70a5: {
        if(reborn::lan::configured()){
            DWORD id=field<DWORD>(cmd,28);std::vector<BYTE> bytes;
            if(syncLanChatProfile() && sharedLobby.networkRequest(reborn::lan::TeamIconLookup,&id,sizeof(id),bytes) && bytes.size()==sizeof(reborn::lan::TeamIcon)){
                reborn::lan::TeamIcon icon={};memcpy(&icon,bytes.data(),sizeof(icon));
                if(icon.size && icon.size<=sizeof(icon.bytes) && specialIconHash(std::string((const char*)icon.bytes,icon.size))==icon.hash){
                    BYTE* p=freshCommand(0x70a6,0x4ff154);field<DWORD>(p,28)=id;field<DWORD>(p,32)=icon.hash;text(p+36,std::string((const char*)icon.bytes,icon.size));response(p);
                }
            }break;
        }
        DWORD id=field<DWORD>(cmd,28);for(const auto& r:specialAccounts())if(r.special.team==id && r.special.teamOwner==r.id && !r.special.teamIcon.empty()) {
            BYTE* p=freshCommand(0x70a6,0x4ff154);field<DWORD>(p,28)=id;field<DWORD>(p,32)=r.special.iconHash;text(p+36,r.special.teamIcon);response(p);break;
        }break;
    }
    case 0x7052: setupEquipment(cmd);break;
    case 0x7051: {
        DWORD id=field<DWORD>(cmd,28),instance=field<DWORD>(cmd,32),before=avatarId;
        auto item=nativeShopItem(id);
        if(item && item->group==1 && id==instance && specialActive(id)) {
            avatarId=id;if(!saveAccount())avatarId=before;
        }
        break;
    }
    case 0x7058: {
        BYTE* p=command(0x7059,0x500814); BYTE* rows=field<BYTE*>(p,32);
        if(!rows) rows=allocate(4*28);
        int requested=field<int>(cmd,28); DWORD count=requested<0?4:1;
        vector(p+28,rows,count,28);
        for(DWORD i=0;i<count;++i) {
            BYTE* row=rows+i*28;
            ZeroMemory(row,28);
            DWORD trainingId=requested<0?(1001u+i):(DWORD)requested;
            field<BYTE*>(row,0)=va(0x4f5ec0);
            field<DWORD>(row,4)=trainingId;
            int idx=trainingCourseIndex(trainingId);
            if(idx>=0 && idx<4) {
                field<WORD>(row,8)=trainingRecords[idx].grade;
                field<DWORD>(row,12)=trainingRecords[idx].scores[0];
                field<DWORD>(row,20)=trainingRecords[idx].scores[1];
                field<DWORD>(row,24)=trainingRecords[idx].scores[2];
            }
        }
        response(p); break;
    }
    case 0x70b1: {
        DWORD newFlags=field<DWORD>(cmd,28);
        DWORD merged=accountGuideFlags|newFlags;
        BYTE* profile=field<BYTE*>(va(0x539670),0);
        if(profile)field<DWORD>(profile,0xb4)=merged;
        if(merged!=accountGuideFlags) {
            accountGuideFlags=merged;
            if(characterCreated)saveAccount();
        }
        // Progress reports can arrive while the native training selection is open.
        break;
    }
    case 0x2011: lobbyList(); break;
    case 0x7019: if(resolutionSpin) { displayChoice=field<int>(resolutionSpin,124); applyDisplay(true); } break;
    case 0x2031: response(command(0x2032,0x5004c0)); break;
    case 0x2034: leaveSharedRoom(); hasRoom=false; syncRoomBotMenu(); response(command(0x7081)); break;
    case 0x2013: roomList(); break;
    case 0x2017: {
        onlinePlayerList();break;
    }
    case 0x2065: {
        if(!leaveSharedRoom()){roomDetail();break;}activePvPRoom={};
        roomSlots=(field<DWORD>(cmd,32)&0xffffu)|1u; roomName=readText(cmd+36);
        roomPassword=readText(cmd+64); roomOptions=readText(cmd+92);
        if(isBotFillMode(roomOption("GameMode",0)) && roomOptions.find("AutoBot=")==std::string::npos)
            roomOptions=withRoomAutoBotOption(roomOptions,true);
        if(logFile) { fprintf(logFile,"room options=%s slots=%lu\n",roomOptions.c_str(),roomSlots); fflush(logFile); }
        bool published=publishPvPRoom();
        if(reborn::lan::configured() && !published){hasRoom=false;syncRoomBotMenu();specialSay(L"局域网房间未创建，请选择支持的对战/合作模式，并检查房主连接。");roomList();break;}
        hasRoom=true; roomDetail(true);
        if(isBotFillMode(roomOption("GameMode",0)))emitRoomSystemChat(roomBotSummaryText());
        break;
    }
    case 0x2061: {
        DWORD id=field<DWORD>(cmd,28),candidateRoom=0,candidateSeat=0;bool joined=false;
        if(lockLobby()){auto r=findRoom(id);if(r && !r->started && (r->password[0]==0 || readText(cmd+32)==r->password)) {
                auto m=localMember();bool duplicate=false;for(const auto& member:r->members)if(member.pid && member.id==m.id)duplicate=true;
                if(!duplicate)for(int i=1;i<reborn::maxPvpPlayers;++i)if((r->slots&(1u<<i)) && !r->members[i].pid){r->members[i]=m;reborn::pvp::resetReady(*r);candidateRoom=r->id;candidateSeat=i;++r->generation;++sharedLobby.data->revision;break;}
            }joined=sharedLobby.unlock() && candidateRoom!=0;}
        if(joined){sharedRoomId=candidateRoom;sharedSeat=candidateSeat;seenRoomGeneration=0;launchedRound=0;}
        if(joined || hasRoom){roomDetail(joined);if(joined && isBotFillMode(roomOption("GameMode",0)))emitRoomSystemChat(roomBotSummaryText());}else{BYTE* fail=command(0x2063);field<DWORD>(fail,28)=12050;response(fail);}break;
    }
    case 0x2064: {
        if(!leaveSharedRoom()){roomDetail();break;}activePvPRoom={};BYTE* p=freshCommand(0x2064,0x500170); field<DWORD>(p,28)=localUserId; response(p); hasRoom=false; syncRoomBotMenu(); break;
    }
    case 0x2071: {
        if(sharedRoomId && sharedSeat!=0){roomDetail();break;}
        roomSlots=(field<DWORD>(cmd,28)&0xffffu)|1u;
        if(sharedRoomId && lockLobby()){auto r=findRoom(sharedRoomId);if(r && sharedSeat==0 && !r->started){r->slots=roomSlots;r->slots|=reborn::pvp::occupied(*r);roomSlots=r->slots;++r->generation;}if(!sharedLobby.unlock()){roomDetail();break;}}
        BYTE* p=command(0x2071); field<DWORD>(p,28)=roomSlots; response(p); break;
    }
    case 0x207a: {
        DWORD target=field<DWORD>(cmd,28);bool removed=false;
        if(sharedRoomId && lockLobby()) {
            auto r=findRoom(sharedRoomId);
            if(r && sharedSeat==0 && reborn::pvp::kickGuest(*r,reborn::pvp::participantId(),localUserId,target)) {
                ++sharedLobby.data->revision;removed=true;
            }
            removed=sharedLobby.unlock() && removed;
        }
        if(logFile){fprintf(logFile,"ROOM kick target=%lu removed=%d\n",target,removed);fflush(logFile);}
        if(removed)roomDetail();break;
    }
    case 0x2076: {
        DWORD target=field<DWORD>(cmd,28),fromSeat=sharedSeat;bool moved=false;
        if(sharedRoomId && lockLobby()) {
            auto r=findRoom(sharedRoomId);
            if(r && !r->started && sharedSeat>0 && sharedSeat<reborn::maxPvpPlayers &&
               target>0 && target<reborn::maxPvpPlayers && target!=sharedSeat &&
               (r->slots&(1u<<target)) && !r->members[target].pid &&
               r->members[sharedSeat].pid==reborn::pvp::participantId()) {
                r->members[target]=r->members[sharedSeat];
                ZeroMemory(&r->members[sharedSeat],sizeof(r->members[sharedSeat]));
                reborn::pvp::resetReady(*r);
                ++r->generation;++sharedLobby.data->revision;
                moved=true;
            }
            if(sharedLobby.unlock() && moved)sharedSeat=target;
            else moved=false;
        }
        if(logFile){fprintf(logFile,"ROOM seat switch from=%lu to=%lu moved=%d\n",fromSeat,target,moved?1:0);fflush(logFile);}
        roomDetail();
        if(!moved && target!=fromSeat) {
            if(fromSeat==0)emitRoomSystemChat(L"房主固定在1号位；联机好友可在2~4号位间自由换座（切到3号位可与房主同队）。");
            else if(target>=reborn::maxPvpPlayers)emitRoomSystemChat(L"真实玩家槽位支持1~4号位，其余空位开局将按设定自动补齐AI。");
        }
        break;
    }
    case 0x207b: {
        reborn::pvp::Room previous={};bool shared=roomSnapshot(previous);
        if(shared && (sharedSeat!=0 || previous.started)){roomDetail();break;}
        bool prevAutoBot=roomOption("AutoBot",1)!=0;
        roomName=readText(cmd+28); roomPassword=readText(cmd+56); roomOptions=readText(cmd+84);
        if(isBotFillMode(roomOption("GameMode",0)) && roomOptions.find("AutoBot=")==std::string::npos)
            roomOptions=withRoomAutoBotOption(roomOptions,prevAutoBot);
        if(shared && !reborn::pvp::sharedMode(roomOption("GameMode",0))) {
            if(reborn::pvp::occupied(previous)>1){adoptRoom(previous);roomDetail();break;}
            if(!leaveSharedRoom()){adoptRoom(previous);roomDetail();break;}
        }
        if(!sharedRoomId)publishPvPRoom();
        if(sharedRoomId && lockLobby()){auto r=findRoom(sharedRoomId);if(r && sharedSeat==0 && !r->started){strncpy_s(r->name,roomName.c_str(),_TRUNCATE);strncpy_s(r->password,roomPassword.c_str(),_TRUNCATE);strncpy_s(r->options,roomOptions.c_str(),_TRUNCATE);reborn::pvp::resetReady(*r);++r->generation;}sharedLobby.unlock();}
        roomDetail(); break; }
    case 0x2072: {
        BYTE* p=command(0x2073); bool ready=field<BYTE>(cmd,28)!=0;
        if(sharedRoomId) {
            bool blockedEmptyMode5=false;
            if(lockLobby()){auto r=findRoom(sharedRoomId);if(r && !r->started && sharedSeat<reborn::maxPvpPlayers && r->members[sharedSeat].pid==reborn::pvp::participantId()){
                    int mode=roomOptionFrom(r->options,"GameMode",0);
                    bool autoBot=roomOptionFrom(r->options,"AutoBot",1)!=0;
                    if(ready && sharedSeat==0 && mode==5 && !autoBot) {
                        int t0=0,t1=0;
                        for(int s=0;s<reborn::maxPvpPlayers;++s)if(r->members[s].pid){if((s%2)==0)++t0;else ++t1;}
                        if(t0==0 || t1==0)blockedEmptyMode5=true;
                    }
                    if(!blockedEmptyMode5) {
                        r->members[sharedSeat]=localMember();r->members[sharedSeat].ready=ready?1:0;++r->generation;
                        if(reborn::pvp::allReady(*r)) {
                            std::string options=r->options;auto random=options.find("GameScene=-1");if(random!=std::string::npos){options.replace(random,12,"GameScene="+std::to_string(GetTickCount()%(mode==6?2:7)));strncpy_s(r->options,options.c_str(),_TRUNCATE);}
                            r->started=r->generation;
                        }
                    }
                }sharedLobby.unlock();}
            roomDetail();
            if(blockedEmptyMode5) {
                if(logFile){fprintf(logFile,"ROOM start blocked: mode 5 AutoBot=0 has empty opposing team\n");fflush(logFile);}
                emitRoomSystemChat(L"团队激斗关闭AI时红蓝双方需至少各有1名玩家；请按 F8 开启AI自动补位，或让好友切到对方阵营。");
            }
            break;
        }
        field<DWORD>(p,28)=ready?1:0; response(p);
        if(ready && hasRoom && InterlockedCompareExchange(&matchRunning,1,0)==0) {
            HANDLE thread=CreateThread(nullptr,0,runMatch,nullptr,0,nullptr); if(thread) CloseHandle(thread); else InterlockedExchange(&matchRunning,0);
        }
        break;
    }
    }
    return 1;
}
#include "native_lobby_qa.h"
#include "ime_qa.h"
#include "native_page_qa.h"
#include "native_commerce_ui.h"
#include "native_special_ui.h"
#include "native_room_mail_ui.h"
#include "native_mail_ui.h"

static void patchPointer(DWORD address,void* value) {
    DWORD old; BYTE* p=va(address);
    VirtualProtect(p,4,PAGE_EXECUTE_READWRITE,&old); *(void**)p=value;
    VirtualProtect(p,4,old,&old); FlushInstructionCache(GetCurrentProcess(),p,4);
}
static HANDLE WINAPI clientInstanceMutex(LPSECURITY_ATTRIBUTES attributes,BOOL owner,LPCWSTR) {
#ifdef REBORN_PAGE_QA
    qaPageInstall();
#endif
    installQaIsolation();
    installDx9Compatibility(logFile,true);
    // Only the retail InitApplication call at 0040D8CA is redirected here.
    // Keep its real mutex handle and Win32 error semantics, but scope the
    // singleton to this client so independent local accounts can run together.
    wchar_t name[96];swprintf_s(name,L"Local\\PatrixReborn.Client.%lu",GetCurrentProcessId());
    HANDLE handle=CreateMutexW(attributes,owner,name);DWORD error=GetLastError();
    if(logFile){fprintf(logFile,"client instance pid=%lu mutex=%p error=%lu\n",GetCurrentProcessId(),handle,error);fflush(logFile);}
    SetLastError(error);return handle;
}
static void allowLocalClients() {
    BYTE* call=va(0x40d8ca);
    const BYTE expected[]={0xff,0x15,0x24,0x41,0x4f,0x00};
    if(memcmp(call,expected,sizeof(expected)))return;
    BYTE replacement[6]={0xe8,0,0,0,0,0x90};
    *(DWORD*)(replacement+1)=(DWORD)((BYTE*)clientInstanceMutex-(call+5));
    DWORD old;VirtualProtect(call,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old);
    memcpy(call,replacement,sizeof(replacement));
    VirtualProtect(call,sizeof(replacement),old,&old);FlushInstructionCache(GetCurrentProcess(),call,sizeof(replacement));
}
static HMODULE WINAPI loadGuardedCore(LPCWSTR name) {
    HMODULE module=LoadLibraryW(name);
    if(module && !reborn::guardRendererFailure(module,logFile)) {
        FreeLibrary(module);SetLastError(ERROR_BAD_EXE_FORMAT);return nullptr;
    }
    return module;
}
static void protectNativeCoreLoad() {
    // Only redirect the patrix_md.dll load in retail 00448C30, before gameInit.
    BYTE* call=va(0x448e63);
    const BYTE expected[]={0xff,0x15,0x0c,0x41,0x4f,0x00};
    if(memcmp(call,expected,sizeof(expected)))return;
    BYTE replacement[6]={0xe8,0,0,0,0,0x90};
    *(DWORD*)(replacement+1)=(DWORD)((BYTE*)loadGuardedCore-(call+5));
    DWORD old=0;if(!VirtualProtect(call,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old))return;
    memcpy(call,replacement,sizeof(replacement));
    VirtualProtect(call,sizeof(replacement),old,&old);FlushInstructionCache(GetCurrentProcess(),call,sizeof(replacement));
}
static void __fastcall loadDefaultLoginAccount(BYTE* self,void*,int arg) {
    ((void (__thiscall*)(void*,int))va(0x404550))(self,arg);
    HWND dialog=self?field<HWND>(self,0x20):nullptr;
    HWND edit=dialog?GetDlgItem(dialog,1003):nullptr;
    if(edit && GetWindowTextLengthW(edit)==0) {
        SetWindowTextW(edit,L"Local");
    }
}
static void installDefaultLoginAccount() {
    // Redirect CPatrixDlg::LoadAccount (0040D491 -> 00404550) so a fresh launch
    // without a remembered account defaults IDC 1003 to "Local" without
    // overriding any account the player chose to remember.
    BYTE* call=va(0x40d491);
    const BYTE expected[]={0xe8,0xba,0x70,0xff,0xff};
    if(memcmp(call,expected,sizeof(expected)))return;
    BYTE replacement[5]={0xe8,0,0,0,0};
    *(DWORD*)(replacement+1)=(DWORD)((BYTE*)loadDefaultLoginAccount-(call+5));
    DWORD old=0;if(!VirtualProtect(call,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old))return;
    memcpy(call,replacement,sizeof(replacement));
    VirtualProtect(call,sizeof(replacement),old,&old);FlushInstructionCache(GetCurrentProcess(),call,sizeof(replacement));
}
// Retail NewRoom reads index*2+2 in two submit paths and count/2-1 on reopen.
// The added ninth item is solo; retain all original even-count indices.
static int __fastcall roomCountForIndex(int index) {return reborn::room::playersForIndex(index);}
static int __fastcall roomIndexForCount(int count) {return reborn::room::indexForPlayers(count);}
static void completeRoomPlayerOptions(BYTE* context) {
    BYTE* combo=context?field<BYTE*>(context,16):nullptr;
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto item=(BYTE* (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?GetItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@I@Z");
    auto add=(long (__thiscall*)(void*,const wchar_t*,void*,short))GetProcAddress(gui,"?AddItem@CDXComboBox@RMDXF@@QAEJPB_WPAXF@Z");
    if(!combo || !item || !add)return;
    unsigned count=0;while(count<9 && item(combo,count))++count;
    while(count<8){wchar_t text[16];swprintf_s(text,L"%u人",(count+1)*2);add(combo,text,nullptr,-1);++count;}
    if(count==8)add(combo,L"单人",nullptr,-1);
}
static void __fastcall roomPveOptions(BYTE* context,void*) {
    ((void (__thiscall*)(void*))va(0x442ae0))(context);completeRoomPlayerOptions(context);
}
static void __fastcall roomPvpOptions(BYTE* context,void*) {
    ((void (__thiscall*)(void*))va(0x4426a0))(context);completeRoomPlayerOptions(context);
}
static void __declspec(naked) roomCountCreate() {
    __asm {
        push eax
        push ecx
        push edx
        mov edi, [edi+90h]
        mov ecx, edi
        call roomCountForIndex
        mov ebx, eax
        pop edx
        pop ecx
        pop eax
        ret
    }
}
static void __declspec(naked) roomCountEdit() {
    __asm {
        push ecx
        push edx
        mov edi, [edi+90h]
        mov ecx, edi
        call roomCountForIndex
        pop edx
        pop ecx
        ret
    }
}
static void __declspec(naked) roomCountReopen() {
    __asm {
        push ecx
        mov ecx, eax
        call roomIndexForCount
        pop ecx
        cdq
        ret
    }
}
static bool installRoomPlayerCounts() {
    struct Site { DWORD address;BYTE expected[10];size_t length;void* hook; };
    const Site sites[]={
        {0x441f65,{0x8b,0xbf,0x90,0,0,0,0x8d,0x5c,0x3f,2},10,(void*)roomCountCreate},
        {0x44208c,{0x8b,0xbf,0x90,0,0,0,0x8d,0x44,0x3f,2},10,(void*)roomCountEdit},
        {0x443ffd,{0x99,0x2b,0xc2,0xd1,0xf8,0x48},6,(void*)roomCountReopen},
    };
    // Only the PVE Start button synthesizes 2071 from occupied seats (room+0xC).
    // Forward the configured open-seat mask (room+8) there; editing slots and
    // the following native Ready command keep their original handlers.
    BYTE* startMask=va(0x42bbeb);
    const BYTE occupiedMaskLoad[]={0x8b,0x88,0x28,0x08,0x00,0x00};
    if(memcmp(startMask,occupiedMaskLoad,sizeof(occupiedMaskLoad)))return false;
    struct ListSite {DWORD address,target;void* hook;};
    const ListSite lists[]={
        {0x44349f,0x442ae0,(void*)roomPveOptions},{0x4435e3,0x442ae0,(void*)roomPveOptions},{0x443db2,0x442ae0,(void*)roomPveOptions},
        {0x4433c7,0x4426a0,(void*)roomPvpOptions},{0x443407,0x4426a0,(void*)roomPvpOptions},{0x443447,0x4426a0,(void*)roomPvpOptions},{0x443e0a,0x4426a0,(void*)roomPvpOptions},
    };
    for(const auto& s:sites)if(memcmp(va(s.address),s.expected,s.length))return false;
    for(const auto& s:lists){BYTE* call=va(s.address);if(call[0]!=0xe8 || call+5+*(LONG*)(call+1)!=va(s.target))return false;}
    DWORD maskProtection=0;
    if(!VirtualProtect(startMask+2,1,PAGE_EXECUTE_READWRITE,&maskProtection))return false;
    startMask[2]=0x24;
    VirtualProtect(startMask+2,1,maskProtection,&maskProtection);FlushInstructionCache(GetCurrentProcess(),startMask,6);
    for(const auto& s:sites){
        BYTE* target=va(s.address);BYTE replacement[10];memset(replacement,0x90,sizeof(replacement));
        replacement[0]=0xe8;*(DWORD*)(replacement+1)=(DWORD)((BYTE*)s.hook-target-5);
        DWORD old=0;if(!VirtualProtect(target,s.length,PAGE_EXECUTE_READWRITE,&old))return false;
        memcpy(target,replacement,s.length);VirtualProtect(target,s.length,old,&old);
        FlushInstructionCache(GetCurrentProcess(),target,s.length);
    }
    for(const auto& s:lists){
        BYTE* call=va(s.address),replacement[5]={0xe8};*(DWORD*)(replacement+1)=(DWORD)((BYTE*)s.hook-call-5);
        DWORD old=0;if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&old))return false;
        memcpy(call,replacement,5);VirtualProtect(call,5,old,&old);FlushInstructionCache(GetCurrentProcess(),call,5);
    }
    return true;
}
static bool installRoomStartUnlock() {
    // Retail Game.exe sub_42DC60 (0x0042DF3C) disables the Room "开始" button
    // unless GameMode==6 (PVE), GameMode==4 with >=2 humans, or both teams have
    // a human player. Redirect directly to loc_42DF7B -> loc_42E022 so solo and
    // same-team hosts can start all PVP modes while preserving the native ready
    // check for every joined human player in the room.
    BYTE* site=va(0x42df3c);
    const BYTE expected[]={
        0x8b,0x2d,0x28,0x46,0x4f,0x00,
        0x68,0xd0,0xbf,0x4f,0x00,
        0x50,0xff,0xd5,0x83,0xc4,0x08
    };
    if(memcmp(site,expected,sizeof(expected)))return false;
    const BYTE replacement[]={0x8b,0x86,0x98,0x00,0x00,0x00,0xeb,0x37};
    DWORD old=0;if(!VirtualProtect(site,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old))return false;
    memcpy(site,replacement,sizeof(replacement));
    VirtualProtect(site,sizeof(replacement),old,&old);
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(replacement));
    return true;
}
static WNDPROC lobbyLifecycleOriginal;
static constexpr UINT lobbyBattleStateMessage=WM_APP+0x46;
static volatile LONG lobbyBattleRequested=0;
static bool lobbyBattleHidden=false,lobbyMusicResume=false;
// Only restore companion windows that were visible on the lobby UI thread.
static std::vector<HWND> battleCompanions;
static BOOL CALLBACK hideBattleCompanion(HWND companion,LPARAM main) {
    if(companion==(HWND)main || !IsWindowVisible(companion))return TRUE;
    if(!SetPropW(companion,L"PatrixBattleHidden",(HANDLE)1))return TRUE;
    battleCompanions.push_back(companion);ShowWindow(companion,SW_HIDE);return TRUE;
}
static int lobbyMusicPausedTrack=-1;
static SRWLOCK lobbyMusicLock=SRWLOCK_INIT;
using LobbyMusicTimer=void (CALLBACK*)(UINT,UINT,DWORD_PTR,DWORD_PTR,DWORD_PTR);
static LobbyMusicTimer lobbyMusicOriginalTimer;
static void CALLBACK lobbyMusicTimer(UINT id,UINT msg,DWORD_PTR user,DWORD_PTR first,DWORD_PTR second) {
    AcquireSRWLockExclusive(&lobbyMusicLock);
    if(!InterlockedCompareExchange(&lobbyBattleRequested,0,0))
        lobbyMusicOriginalTimer(id,msg,user,first,second);
    ReleaseSRWLockExclusive(&lobbyMusicLock);
}
static bool installWindowedLobby() {
    // Game.exe's CRMGameApp::ToggleFullScreen override is the shared endpoint
    // for config loading, settings previews and the keyboard shortcut. Leave
    // the native config reader/writer and its FullScreen preference intact.
    BYTE* site=va(0x4481c0);
    const BYTE expected[]={0x56,0x8b,0xf1,0xff,0x96,0x6c,0x01,0,0,0x84,0xc0,0x74,0x09};
    if(memcmp(site,expected,sizeof(expected)))return false;
    DWORD old=0;
    if(!VirtualProtect(site,1,PAGE_EXECUTE_READWRITE,&old))return false;
    *site=0xc3; // ret: thiscall with no stack arguments
    const BOOL restored=VirtualProtect(site,1,old,&old);
    const BOOL flushed=FlushInstructionCache(GetCurrentProcess(),site,1);
    return restored && flushed;
}

static bool installLobbyMusicTimer() {
    // Retail's multimedia callback replaces a paused song with a new one.
    // Serialize it with UI-thread pause/resume and suspend only during a match.
    BYTE* site=va(0x4465e0);const BYTE expected[]={0x64,0xa1,0,0,0,0};
    if(memcmp(site,expected,sizeof(expected)))return false;
    BYTE* stub=(BYTE*)VirtualAlloc(nullptr,11,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    if(!stub)return false;
    memcpy(stub,site,6);stub[6]=0xe9;*(DWORD*)(stub+7)=(DWORD)(site+6-(stub+11));
    FlushInstructionCache(GetCurrentProcess(),stub,11);
    DWORD old=0;if(!VirtualProtect(site,6,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(stub,0,MEM_RELEASE);return false;}
    lobbyMusicOriginalTimer=(LobbyMusicTimer)stub;
    BYTE jump[6]={0xe9,0,0,0,0,0x90};*(DWORD*)(jump+1)=(DWORD)((BYTE*)lobbyMusicTimer-site-5);
    memcpy(site,jump,6);VirtualProtect(site,6,old,&old);FlushInstructionCache(GetCurrentProcess(),site,6);
    return true;
}
static void applyLobbyBattleState(HWND window) {
    const bool active=InterlockedCompareExchange(&lobbyBattleRequested,0,0)!=0;
    if(active==lobbyBattleHidden || InterlockedCompareExchange(&lobbyClosing,0,0))return;
    AcquireSRWLockExclusive(&lobbyMusicLock);
    BYTE* app=*(BYTE**)va(0x53966c);
    if(app && lobbyMusicOriginalTimer) {
        int track=*(int*)(app+0x27ec);
        if(active) {
            auto getAudio=*(BYTE* (__thiscall**)(void*,unsigned))va(0x4f4af8);
            BYTE* audio=track!=-1?getAudio(*(void**)(app+24),(unsigned)track):nullptr;
            lobbyMusicResume=audio && ((bool (__thiscall*)(void*))(*(void***)audio)[5])(audio);
            lobbyMusicPausedTrack=track;
            ((void (__thiscall*)(void*,char))va(0x446a50))(app,0);
        } else {
            if(lobbyMusicResume && track==lobbyMusicPausedTrack)
                ((void (__thiscall*)(void*,char))va(0x446a50))(app,1);
            lobbyMusicResume=false;lobbyMusicPausedTrack=-1;
        }
    }
    ReleaseSRWLockExclusive(&lobbyMusicLock);
    lobbyBattleHidden=active;
    if(active) {
        EnumThreadWindows(GetCurrentThreadId(),hideBattleCompanion,(LPARAM)window);
        ShowWindow(window,SW_HIDE);
    } else {
        for(HWND companion:battleCompanions)if(IsWindow(companion) && RemovePropW(companion,L"PatrixBattleHidden"))
            ShowWindow(companion,SW_SHOWNA);
        battleCompanions.clear();ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);
    }
    if(logFile){fprintf(logFile,"LOBBY battle active=%d visible=%d musicSuspended=%d uiThread=%lu\n",active,IsWindowVisible(window),active && lobbyMusicOriginalTimer,GetCurrentThreadId());fflush(logFile);}
}
static void requestLobbyBattleState(bool active) {
    InterlockedExchange(&lobbyBattleRequested,active?1:0);
    HWND target=(HWND)InterlockedCompareExchangePointer((PVOID volatile*)&lobbyLifecycleWindow,nullptr,nullptr);
    if(target && IsWindow(target) && !InterlockedCompareExchange(&lobbyClosing,0,0)) {
        DWORD_PTR result=0;
        if(!SendMessageTimeoutW(target,lobbyBattleStateMessage,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,2000,&result))
            PostMessageW(target,lobbyBattleStateMessage,0,0);
    }
}
static HANDLE lobbyTitleStopEvent = nullptr;
static HANDLE lobbyTitleThread = nullptr;
static volatile LONG lobbyTitleStopping = 0;
static void stopMaintainTitleThread(bool waitForExit) {
    InterlockedExchange(&lobbyTitleStopping, 1);
    if (lobbyTitleStopEvent) SetEvent(lobbyTitleStopEvent);
    if (waitForExit && lobbyTitleThread) {
        DWORD waited = WaitForSingleObject(lobbyTitleThread, 1000);
        CloseHandle(lobbyTitleThread);
        lobbyTitleThread = nullptr;
        if (waited == WAIT_OBJECT_0 && lobbyTitleStopEvent) {
            CloseHandle(lobbyTitleStopEvent);
            lobbyTitleStopEvent = nullptr;
        }
    }
}
static LRESULT CALLBACK lobbyLifecycleProc(HWND window,UINT message,WPARAM wp,LPARAM lp){
    if(message==lobbyBattleStateMessage){applyLobbyBattleState(window);return 0;}
    if(lobbyBattleHidden && message==WM_WINDOWPOSCHANGING && lp) {
        auto pos=(WINDOWPOS*)lp;
        if(pos->flags&SWP_SHOWWINDOW)pos->flags=(pos->flags&~SWP_SHOWWINDOW)|SWP_HIDEWINDOW|SWP_NOACTIVATE;
    }
    if(lobbyBattleHidden && message==WM_SYSCOMMAND && ((wp&0xfff0)==SC_MINIMIZE || (wp&0xfff0)==SC_RESTORE))return 0;
    if(message==WM_KEYDOWN && wp==VK_F8 && !(lp&(1u<<30))) {
        std::lock_guard<std::mutex> lock(accountMutex);
        if(hasRoom && isBotFillMode(roomOption("GameMode",0)) && !InterlockedCompareExchange(&matchRunning,0,0)) {
            toggleRoomAutoBot(-1);
            return 0;
        }
    }
    if(message==WM_SYSCOMMAND && (wp&0xfff0)==roomBotMenuCommand) {
        std::lock_guard<std::mutex> lock(accountMutex);
        toggleRoomAutoBot(-1);
        return 0;
    }
    if(message==0x7081 && *va(0x539669)!=0) {
        // Training Hall Cancel (0x4824E6) sets g_539669=1 after sending 0x2034.
        // Dismiss Training/ChangeLobby popups and let Game.exe 0x454EC6 immediately
        // transition into real Lobby ("Patrix Reborn", id=1).
        closeNativePopupPanels();
        *va(0x539669)=0;
        *va(0x539668)=0;
        *(DWORD*)va(0x537630)=1;
        if(logFile){fprintf(logFile,"training hall cancel -> redirecting 0x7081 into real lobby\n");fflush(logFile);}
    }
    if(message==WM_CLOSE){
        InterlockedExchange(&lobbyClosing,1);
        sharedLobby.requestClosing();
        if(runMatchStopEvent)SetEvent(runMatchStopEvent);
        stopMaintainTitleThread(false);
    }
    if(message==WM_DESTROY){
        InterlockedExchange(&lobbyClosing,1);
        sharedLobby.requestClosing();
        if(runMatchStopEvent)SetEvent(runMatchStopEvent);
        stopMaintainTitleThread(true);
        uninstallDx9Compatibility();
        DWORD closeStarted=GetTickCount();
        bool closed=sharedLobby.closeNetwork();
        if(logFile){fprintf(logFile,"LOBBY lifecycle destroy closed=%d elapsedMs=%lu\n",closed,GetTickCount()-closeStarted);fflush(logFile);}
    }
    LRESULT result=CallWindowProcW(lobbyLifecycleOriginal,window,message,wp,lp);
    if(message==WM_NCDESTROY && window==lobbyLifecycleWindow){
        lobbyLifecycleWindow=nullptr;
        InterlockedCompareExchangePointer((PVOID volatile*)&gameWindow,nullptr,window);
    }
    return result;
}
static void bindLobbyLifecycle(HWND window){
    if(lobbyLifecycleWindow || !window || !IsWindow(window) || GetDlgItem(window,1003))return;
    if(GetWindowThreadProcessId(window,nullptr)!=GetCurrentThreadId())return;
    auto original=(WNDPROC)GetWindowLongPtrW(window,GWLP_WNDPROC);
    if(!original || original==lobbyLifecycleProc)return;
    lobbyLifecycleOriginal=original;
    SetLastError(0);
    if(SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)lobbyLifecycleProc) || !GetLastError()){
        lobbyLifecycleWindow=window;
        if(HMENU menu=GetSystemMenu(window,FALSE)) {
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
            AppendMenuW(menu,MF_STRING|MF_CHECKED|MF_GRAYED,roomBotMenuCommand,L"房间 AI 自动补位 (F8)");
        }
    }
}
static void bindLobbyWindowOnUiThread(HWND window){
    if(!window || !IsWindow(window) || GetDlgItem(window,1003))return;
    if(GetWindowThreadProcessId(window,nullptr)!=GetCurrentThreadId())return;
    InterlockedExchangePointer((PVOID volatile*)&gameWindow,window);
    bindLobbyLifecycle(window);
#ifdef REBORN_PAGE_QA
    qaPageBind(window);
#endif
#ifdef REBORN_IME_QA
    qaImeBind(window);
#endif
}
static BOOL CALLBACK title(HWND hwnd,LPARAM) {
    if(InterlockedCompareExchange(&lobbyTitleStopping,0,0)!=0) return FALSE;
    DWORD pid=0; GetWindowThreadProcessId(hwnd,&pid);
    if(pid==GetCurrentProcessId() && !GetWindow(hwnd,GW_OWNER) && IsWindowVisible(hwnd)) {
        RECT area={};GetClientRect(hwnd,&area);
        if(area.right<200 || area.bottom<200)return TRUE;
        if(!lobbyLifecycleWindow && !GetDlgItem(hwnd,1003)) {
            InterlockedExchangePointer((PVOID volatile*)&gameWindow,hwnd);
        }
        // Never call GetWindowTextW across threads on a same-process HWND: Win32 sends
        // synchronous WM_GETTEXT with infinite timeout, which deadlocks WM_DESTROY join.
        wchar_t text[128]={}; DWORD_PTR textLen=0;
        if(!SendMessageTimeoutW(hwnd,WM_GETTEXT,_countof(text),(LPARAM)text,
                                SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&textLen)) {
            return InterlockedCompareExchange(&lobbyTitleStopping,0,0)==0 ? TRUE : FALSE;
        }
        text[_countof(text)-1]=0;
        if((!wcscmp(text,L"PatrixDlg") || !wcscmp(text,L"纸客帝国") || !*text) &&
           InterlockedCompareExchange(&lobbyTitleStopping,0,0)==0) {
            DWORD_PTR ignored=0;
            SendMessageTimeoutW(hwnd,WM_SETTEXT,0,(LPARAM)L"Patrix Reborn",
                                SMTO_ABORTIFHUNG|SMTO_BLOCK,150,&ignored);
        }
        static bool inspected=false;
        if(!inspected && GetDlgItem(hwnd,1003) && InterlockedCompareExchange(&lobbyTitleStopping,0,0)==0) {
            inspected=true;
            EnumChildWindows(hwnd,[](HWND child,LPARAM)->BOOL {
                wchar_t type[128]={}; GetClassNameW(child,type,128);
                if(logFile) { fwprintf(logFile,L"login control %p %s\n",child,type); fflush(logFile); }
                return TRUE;
            },0);
        }
    }
    return TRUE;
}
static DWORD WINAPI maintainTitle(void*) {
    while(InterlockedCompareExchange(&lobbyTitleStopping,0,0)==0) {
        EnumWindows(title,0);
#ifdef REBORN_LOCAL_PVP_QA
        if(InterlockedCompareExchange(&lobbyTitleStopping,0,0)==0) {
            BYTE* center=field<BYTE*>(va(0x532b70),0);
            HWND target=center?field<HWND>(center,789620):nullptr;
            if(target && IsWindow(target))qaBindLobbyWindow(target);
        }
#endif
        if(lobbyTitleStopEvent) {
            if(WaitForSingleObject(lobbyTitleStopEvent,1000)==WAIT_OBJECT_0) break;
        } else {
            Sleep(1000);
        }
    }
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID reserved) {
    if(reason==DLL_PROCESS_DETACH) {
        InterlockedExchange(&lobbyClosing,1);
        sharedLobby.requestClosing();
        if(runMatchStopEvent)SetEvent(runMatchStopEvent);
        stopMaintainTitleThread(false);
        if(!reserved) {
            uninstallDx9Compatibility();
            if(lobbyTitleThread){CloseHandle(lobbyTitleThread);lobbyTitleThread=nullptr;}
            if(lobbyTitleStopEvent){CloseHandle(lobbyTitleStopEvent);lobbyTitleStopEvent=nullptr;}
            if(runMatchStopEvent){CloseHandle(runMatchStopEvent);runMatchStopEvent=nullptr;}
        } else {
            clearDx9CompatibilityLog();
        }
        return TRUE;
    }
    if(reason!=DLL_PROCESS_ATTACH) return TRUE;
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    if(HMODULE msvcr80=GetModuleHandleA("MSVCR80.dll")) {
        using SetAbortFn=unsigned int (__cdecl*)(unsigned int,unsigned int);
        if(auto fn=(SetAbortFn)GetProcAddress(msvcr80,"_set_abort_behavior")) fn(0,3u);
    }
    adapterInstance=module;
    DisableThreadLibraryCalls(module); game=(BYTE*)GetModuleHandleW(nullptr);
    GetModuleFileNameW(nullptr,root,MAX_PATH); *wcsrchr(root,L'\\')=0;
    wchar_t path[MAX_PATH]; swprintf_s(path,L"%s\\offline_dev\\analysis\\native-backend-%lu.log",root,GetCurrentProcessId());
    for(int attempt=0;attempt<5 && !logFile;++attempt) {
        logFile=_wfsopen(path,L"w",_SH_DENYNO);
        if(!logFile && attempt<4)Sleep(20);
    }
    const bool windowedLobby=installWindowedLobby();
    if(logFile){fprintf(logFile,"Lobby windowed mode installed=%d\n",windowedLobby);fflush(logFile);}
    if(!windowedLobby)return FALSE;
    installKeyboardLayoutLoopGuard();
    installDx9Compatibility(logFile);
    allowLocalClients();
    protectNativeCoreLoad();
    installDefaultLoginAccount();
    bool roomStartUnlocked=installRoomStartUnlock();
    bool musicTimerInstalled=installLobbyMusicTimer();
    if(logFile){fprintf(logFile,"lobby native BGM lifecycle installed=%d\n",musicTimerInstalled);fflush(logFile);}
    bool roomCountsInstalled=installRoomPlayerCounts();
    if(logFile){fprintf(logFile,"room player counts installed=%d soloIndex=8 maxPlayers=16\n",roomCountsInstalled);fflush(logFile);}
    if(logFile){fprintf(logFile,"room start unlock installed=%d\n",roomStartUnlocked);fflush(logFile);}
    bool mailUiInstalled=installNativeRoomMailRecipient();
    bool offlineProfilesInstalled=installNativeOfflineProfileViews();
    bool teamAnnouncementInstalled=installNativeLanTeamAnnouncement();
    if(logFile){fprintf(logFile,"LAN team announcement repair installed=%d\n",teamAnnouncementInstalled);fflush(logFile);}
    if(logFile){fprintf(logFile,"offline profile views installed=%d\n",offlineProfilesInstalled);fflush(logFile);}
    bool achievementLayoutInstalled=installAchievementDescriptionLayout();
    if(logFile){fprintf(logFile,"achievement description layout installed=%d\n",achievementLayoutInstalled);fflush(logFile);}
    if(logFile){fprintf(logFile,"room mail recipient repair installed=%d\n",mailUiInstalled);fflush(logFile);}
    bool mailPagingInstalled=installNativeMailPaging();
    if(logFile){fprintf(logFile,"mail paging repair installed=%d\n",mailPagingInstalled);fflush(logFile);}
    bool commerceInstalled=installCommerceCallbacks();
    bool specialInstalled=installSpecialCallbacks();
    if(logFile){fprintf(logFile,"special callbacks installed=%d\n",specialInstalled);fflush(logFile);}
    if(logFile){fprintf(logFile,"commerce callbacks installed=%d\n",commerceInstalled);fflush(logFile);}
    int imePatched=reborn::restoreModernIme();
    int imeLayoutPatched=reborn::stabilizeGameImeLayout(game);
#ifdef REBORN_IME_QA
    qaImeInstall();
#endif
    if(logFile){fprintf(logFile,"IME TSF compatibility constructors=%d layoutSites=%d\n",imePatched,imeLayoutPatched);fflush(logFile);}
    displaySettings=reborn::loadDisplay();displayChoice=reborn::displayIndex(displaySettings);
    // Navigation changes only the two embedded WebBrowser controls.
    swprintf_s(flashUrl,L"file:///%s/offline_dev/resources/web/welcome.html",root);
    swprintf_s(newsUrl,L"file:///%s/offline_dev/resources/web/news.html",root);
    for(wchar_t* p=flashUrl;*p;++p) if(*p==L'\\') *p=L'/';
    for(wchar_t* p=newsUrl;*p;++p) if(*p==L'\\') *p=L'/';
    patchPointer(0x40d02d,flashUrl); patchPointer(0x40d09d,newsUrl);
    patchPointer(0x504e4c+28,(void*)connectLocal); patchPointer(0x504e4c+32,(void*)sendLocal);
    patchPointer(0x504e4c+8,(void*)updateLocal);
    patchPointer(0x4fea20,(void*)settingsPanel);
    lobbyClosing=0;
    runMatchStopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    lobbyTitleStopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    lobbyTitleStopping=0;
    lobbyTitleThread=CreateThread(nullptr,0,maintainTitle,nullptr,0,nullptr);
    installQaIsolation();
    return TRUE;
}
