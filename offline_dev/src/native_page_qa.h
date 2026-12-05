#pragma once
#ifdef REBORN_PAGE_QA
static void __fastcall nativeMailPage(BYTE* mail,void*);
// Opt-in, disposable native UI client. No Frida, synthetic page, watchdog or exit.
static BYTE* qaRootPanel(long id) {
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
    auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
    // Retail Game.exe obtains UI roots from the manager's embedded panel (+76).
    // A named child's parent can instead be an inner content panel.
    return manager && get?get(manager()+76,id):nullptr;
}
static bool qaPopupActive(BYTE* popup) {
    if(!popup)return false;auto manager=(BYTE* (__cdecl*)())GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
    if(!manager)return false;BYTE* m=manager(),*first=field<BYTE*>(m,524),*end=field<BYTE*>(m,528);
    for(BYTE* p=first;p && p<end;p+=4)if(field<BYTE*>(p,0)==popup)return true;return false;
}
static bool qaPressNativeButton(BYTE* button) {
    if(!button)return false;HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");
    auto key=(bool (__thiscall*)(void*,UINT,UINT,LPARAM))GetProcAddress(gui,"?HandleKey@CDXButton@RMDXF@@UAE_NIIJ@Z");
    BYTE* panel=field<BYTE*>(button,64);if(!panel || !focus || !key)return false;
    // Native key-up also handles a popup's OK/Cancel result; OnHotKey only emits
    // the generic button event and does not execute that native return branch.
    focus(panel,button);bool down=key(button,WM_KEYDOWN,VK_RETURN,1);
    bool up=key(button,WM_KEYUP,VK_RETURN,0xc0000001);return down && up;
}
static WNDPROC qaPageOriginal;
static HWND qaPageWindow;
static BYTE* qaRoomContextSource;
static bool qaPageCapture() {
    wchar_t path[MAX_PATH];swprintf_s(path,L"%s\\offline_dev\\analysis\\native-panel-%lu.bmp",root,GetCurrentProcessId());
    return qaCaptureD3D9(logFile,qaCaptureDevice,"native-panel",[&](FILE** file){return _wfopen_s(file,path,L"wb");});
}
static HHOOK qaPageActivationHook;
static LRESULT CALLBACK qaPageActivation(int code,WPARAM wp,LPARAM lp) {
    if(code==HCBT_ACTIVATE)return 1;
    return CallNextHookEx(qaPageActivationHook,code,wp,lp);
}
static void qaPageInstall() {
    char visible[2];if(GetEnvironmentVariableA("REBORN_PAGE_QA_FOREGROUND",visible,sizeof(visible)))return;
    // Keep the test window visible without stealing the user's keyboard focus.
    qaPageActivationHook=SetWindowsHookExW(WH_CBT,qaPageActivation,nullptr,GetCurrentThreadId());
}
static BYTE* qaPageControl(const wchar_t* groupName,const wchar_t* name) {
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll"),common=GetModuleHandleW(L"RMCommon.dll");
    auto construct=(void* (__thiscall*)(void*,const wchar_t*,unsigned long))GetProcAddress(common,"??0CRMStringW@RMDXF@@QAE@PB_WK@Z");
    auto destruct=(void (__thiscall*)(void*))GetProcAddress(common,"??1CRMStringW@RMDXF@@QAE@XZ");
    auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalControlManager@CDXControlManager@RMDXF@@SAPAV12@XZ");
    auto lookup=(BYTE* (__thiscall*)(void*,void*,void*))GetProcAddress(gui,"?GetControl@CDXControlManager@RMDXF@@QAEPAVCDXControl@2@ABVCRMStringW@2@0@Z");
    alignas(4) BYTE group[16]={},key[16]={};
    construct(group,groupName,0xffffffff);construct(key,name,0xffffffff);
    BYTE* control=lookup(manager(),group,key);destruct(key);destruct(group);return control;
}
static BYTE* qaAchievementPopup() {
    // Social and NewAchievement both use root ID 35. Resolve the notification
    // through its named child so a social panel cannot be treated as a button.
    BYTE* label=qaPageControl(L"NewAchievement",L"AchievementName");
    return label?field<BYTE*>(label,64):nullptr;
}
static __declspec(noinline) LRESULT CALLBACK qaPageDispatch(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==0x7075 && wp){
        BYTE* packet=(BYTE*)wp;auto body=readWideText(packet+64);
        int size=WideCharToMultiByte(CP_UTF8,0,body.data(),(int)body.size(),nullptr,0,nullptr,nullptr);
        std::string utf8(size,0);if(size)WideCharToMultiByte(CP_UTF8,0,body.data(),(int)body.size(),utf8.data(),size,nullptr,nullptr);
        fprintf(logFile,"CHAT native delivered sender=%lu channel=%lu target=%lu text=%s\n",field<DWORD>(packet,8),field<DWORD>(packet,28),field<DWORD>(packet,32),utf8.c_str());
        fprintf(logFile,"CHAT native units sender=%lu channel=%lu target=%lu length=%u units=",field<DWORD>(packet,8),field<DWORD>(packet,28),field<DWORD>(packet,32),(unsigned)body.size());
        for(wchar_t ch:body)fprintf(logFile,"%04x",(unsigned)ch);fprintf(logFile,"\n");fflush(logFile);
    }
    if(message==0x7076){fprintf(logFile,"CHAT native rejected\n");fflush(logFile);}
    if(message==WM_APP+0x3c0) {
        fprintf(logFile,"PAGE begin command=%u value=%ld\n",(unsigned)wp,(long)lp);fflush(logFile);
        struct Completion {
            WPARAM command;LPARAM value;
            ~Completion(){fprintf(logFile,"PAGE complete command=%u value=%ld\n",(unsigned)command,(long)value);fflush(logFile);}
        } completion{wp,lp};
        if(wp>=220 && wp<=223) {
            BYTE* app=field<BYTE*>(va(0x53966c),0);
            auto manager=*(BYTE* (__cdecl**)())va(0x4f4a10);
            auto get=*(BYTE* (__thiscall**)(void*,long))va(0x4f49d4);
            BYTE* m=manager();BYTE** first=field<BYTE**>(m,524);BYTE** end=field<BYTE**>(m,528);
            BYTE* top=first && end>first?end[-1]:nullptr;
            BYTE* list=qaPageControl(L"Training",L"TrainingList");
            BYTE* hall=list?field<BYTE*>(list,64):nullptr;
            if(wp==220){
                fprintf(logFile,"FLOW topId=%ld topType=%ld hall=%d welcome=%d guide=%lu selected=%ld\n",
                    top?(long)field<DWORD>(top,4):-1L,top?(long)field<DWORD>(top,8):-1L,
                    top && top==hall,*va(0x539658),accountGuideFlags,app?(long)field<DWORD>(app,0x26f8):-1L);fflush(logFile);return 1;
            }
            if(wp==221){
                BYTE* start=app?field<BYTE*>(app,0x7d8):nullptr;
                if(!start || !(field<BYTE>(start,56)&0x20))return 0;
                auto click=(void (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
                if(!click)return 0;
                fprintf(logFile,"FLOW Start control=%lu type=%lu flags=%u\n",field<DWORD>(start,4),field<DWORD>(start,8),field<BYTE>(start,56));fflush(logFile);
                click(start);return 1;
            }
            if(!hall || top!=hall)return 0;
            if(wp==223 && (lp==1 || lp==2))return qaPressNativeButton(get(hall,(long)lp));
            if(wp!=222 || lp<0 || lp>3)return 0;
            auto select=(void (__thiscall*)(void*,int))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");
            if(!select || !list)return 0;
            select(list,(int)lp);return 1;
        }
        if(wp>=185 && wp<=188) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            if(wp==185){
                BYTE* button=lp?qaPageControl(L"GameRoom",L"ChangeDetail"):qaPageControl(L"FreeGameUI",L"CreateRoom");
                auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
                fprintf(logFile,"ROOMCOUNT opening button=%p\n",button);fflush(logFile);
                if(lp && button){
                    auto mouse=(bool (__thiscall*)(void*,UINT,const POINT&,UINT,LPARAM))GetProcAddress(gui,"?HandleMouse@CDXRadioButton@RMDXF@@UAE_NIABUtagPOINT@@IJ@Z");
                    if(!mouse)return 0;POINT point={790,620};
                    mouse(button,WM_LBUTTONDOWN,point,MK_LBUTTON,0);mouse(button,WM_LBUTTONUP,point,0,0);return 1;
                }
                if(button && click)click(button);
                return button && click?1:0;
            }
            BYTE* combo=qaPageControl(L"NewRoom",L"PersonNumber");
            auto select=(long (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?SetSelectedByIndex@CDXComboBox@RMDXF@@QAEJI@Z");
            auto selected=(BYTE* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@XZ");
            if(!combo || !select || !selected)return 0;
            if(wp==186){
                BYTE* mode=qaPageControl(L"NewRoom",L"GameMode");
                if(lp<0 || lp>8 || !mode)return 0;
                select(mode,4);select(combo,(unsigned)lp);
            }
            if(wp==187){
                BYTE* panel=qaRootPanel(1);
                auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
                BYTE* button=panel && get?get(panel,1):nullptr;
                bool pressed=qaPressNativeButton(button);
                fprintf(logFile,"ROOMCOUNT submitted pressed=%d panel=%p\n",pressed?1:0,panel);fflush(logFile);
                return pressed?1:0;
            }
            BYTE* item=selected(combo);const wchar_t* value=item?field<const wchar_t*>(item,0):nullptr;
            fprintf(logFile,"ROOMCOUNT choice requested=%ld index=%d enabled=%d utf16=",(long)lp,field<int>(combo,144),(field<BYTE>(combo,56)&0x20)!=0);
            if(value)for(const wchar_t* c=value;*c;++c)fprintf(logFile,"%04x",(unsigned)*c);
            BYTE* scene=activeNativeScene();
            fprintf(logFile,"\nROOMCOUNT nativeMask=%lu scene=%lu\n",roomSlots,scene?field<DWORD>(scene,4):0);fflush(logFile);return 1;
        }
        if(wp==184){
            // A fresh account reaches the same production character command as
            // the retail creation panel. No fixture or persisted value is written.
            if((!GetEnvironmentVariableA("REBORN_PAGE_QA_CREATE_CHARACTER",nullptr,0) &&
                !GetEnvironmentVariableA("REBORN_PAGE_QA_ACHIEVEMENT_TICK",nullptr,0)) ||
               characterCreated || accountFile.empty() || matchRunning)return 0;
            wchar_t proposed[64]=L"AchievementGuiQA";
            GetEnvironmentVariableW(L"REBORN_PAGE_QA_CHARACTER",proposed,_countof(proposed));
            const auto name=ansi(proposed);if(name.empty() || name.size()>24 || name.find_first_of("\r\n=")!=std::string::npos)return 0;
            BYTE request[80]={};field<WORD>(request,4)=0x701a;text(request+36,name);
            field<WORD>(request,64)=77;field<DWORD>(request,68)=150179999;
            const int accepted=sendLocal(nullptr,nullptr,request);
            fprintf(logFile,"ACHQA character requested accepted=%d created=%d gold=%lu name=%s source=production-command\n",accepted,characterCreated,accountGold,characterName.c_str());fflush(logFile);
            return accepted && characterCreated?1:0;
        }
        if(wp==185){
            const DWORD packed=(DWORD)(ULONG_PTR)lp;const int panelId=(int)(packed>>16),controlId=(int)(packed&0xffff);
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            BYTE* panel=qaRootPanel(panelId),*control=panel && get?get(panel,controlId):nullptr;
            bool pressed=qaPressNativeButton(control);
            fprintf(logFile,"QA_NATIVE_BUTTON panel=%d control=%d found=%d pressed=%d\n",panelId,controlId,control?1:0,pressed?1:0);fflush(logFile);
            return pressed?1:0;
        }
        if(wp==186){
            HKL beforeLayout=GetKeyboardLayout(0),synthetic=(HKL)((ULONG_PTR)beforeLayout^1);
            LONG beforeBlocks=InterlockedCompareExchange(&keyboardLayoutLoopBlocks,0,0);
            for(int i=0;i<16;++i)SendMessageW(window,WM_INPUTLANGCHANGE,0,(LPARAM)synthetic);
            HKL afterLayout=GetKeyboardLayout(0);
            LONG blocked=InterlockedCompareExchange(&keyboardLayoutLoopBlocks,0,0)-beforeBlocks;
            bool stable=afterLayout==beforeLayout && blocked==16;
            fprintf(logFile,"QA_KEYBOARD_LAYOUT messages=16 blocked=%ld stable=%d before=%p after=%p\n",blocked,stable?1:0,beforeLayout,afterLayout);fflush(logFile);
            return stable?1:0;
        }
        wchar_t cooperativeEnabled[2];
        if((wp==168 || wp==169) && GetEnvironmentVariableW(L"REBORN_PAGE_QA_COOPERATIVE_PVE",cooperativeEnabled,2)){
            if(!characterCreated)return 0;
            if(wp==168){
                if(lp<0 || lp>2)return 0;
                BYTE request[140]={};field<WORD>(request,4)=0x2065;field<DWORD>(request,32)=15;
                text(request+36,"Cooperative QA");text(request+64,"");
                std::string options="RoomMode=FreeMode|GameMode=6|Difficulty=1|GameScene="+std::to_string(lp==2?-1:(int)lp);
                text(request+92,options);sendLocal(nullptr,nullptr,request);
                fprintf(logFile,"COOPQA room id=%lu scene=%ld shared=%d\n",sharedRoomId,(long)lp,sharedRoomId!=0);fflush(logFile);return 1;
            }
            BYTE request[40]={};field<WORD>(request,4)=0x2072;field<BYTE>(request,28)=(BYTE)(lp!=0);sendLocal(nullptr,nullptr,request);return 1;
        }
        if(wp==167){
            std::lock_guard<std::mutex> lock(accountMutex);nativeLanTeamSync(false,true);
            BYTE* profile=field<BYTE*>(va(0x539670),0);BYTE* row=profile?profile+244:nullptr;
            fprintf(logFile,"LANTEAMQA snapshot team=%lu native=%lu owner=%lu nativeOwner=%lu members=%lu revision=%lu pending=%lu createBadges=%lu iconBadges=%lu icon=%lu points=%lu nativePoints=%lu message=",
                specialState.team,profile?field<DWORD>(profile,176):0,specialState.teamOwner,row?field<DWORD>(row+92,4):0,nativeLanTeamState.view.summary.members,
                specialState.teamRevision,specialState.lanTeamPaid.action,itemCounts.count(414011)?itemCounts.at(414011):0,itemCounts.count(414012)?itemCounts.at(414012):0,specialState.iconHash,
                nativeLanTeamState.view.summary.points,row?field<DWORD>(row,56):0);
            for(unsigned char ch:specialState.teamMessage)fprintf(logFile,"%02x",ch);fprintf(logFile,"\n");
            if(row && specialState.team)for(int group=0;group<2;++group){BYTE* first=field<BYTE*>(row+160+group*16,4),*end=field<BYTE*>(row+160+group*16,8);
                for(BYTE* member=first;member && member<end;member+=68)fprintf(logFile,"LANTEAMQA member id=%lu duty=%lu online=%u name=%s\n",field<DWORD>(member,4),field<DWORD>(member,64),field<BYTE>(member,44),readText(member+8).c_str());}
            fflush(logFile);return 1;
        }
        if(wp==173){SetEnvironmentVariableA("REBORN_PAGE_QA_TEAM_PAUSE_COMMIT",lp?"1":nullptr);return 1;}
        if(wp==178){
            if(!GetEnvironmentVariableA("REBORN_PAGE_QA_TEAM_FIXTURE",nullptr,0))return 0;
            std::lock_guard<std::mutex> lock(accountMutex);if(!specialState.team || (lp!=1 && lp!=2))return 0;
            auto previous=specialState;specialState.combat.teams[specialState.team]=lp==1?reborn::TeamCombat{2,1,0,1300}:reborn::TeamCombat{3,1,1,2100};
            bool saved=saveAccount();if(!saved)specialState=previous;
            fprintf(logFile,"LANTEAMQA contributionFixture saved=%u\n",saved?1u:0u);fflush(logFile);return saved?1:0;
        }
        if(wp==179){
            auto path=std::wstring(root)+L"\\offline_dev\\analysis\\team-icon.png";HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE)return 0;DWORD read=0;char bytes[4096]={};bool ok=ReadFile(file,bytes,sizeof(bytes),&read,nullptr)!=0;CloseHandle(file);if(!ok || !read)return 0;
            BYTE request[80]={};field<WORD>(request,4)=0x70a6;field<DWORD>(request,28)=specialState.team;text(request+36,std::string(bytes,read));sendLocal(nullptr,nullptr,request);return 1;
        }
        if(wp==180){
            BYTE* button=qaPageControl(L"STeam",L"CreateTeam");
            return qaPressNativeButton(button)?1:0;
        }
        if(wp==181){
            BYTE* box=qaPageControl(L"STeam",L"CheckOffLine");
            auto toggle=(void (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?OnHotKey@CDXCheckBox@RMDXF@@UAEXXZ");
            if(box && toggle)toggle(box);
            fprintf(logFile,"LANTEAMQA offlineCheckbox invoked=%u\n",box && toggle?1u:0u);fflush(logFile);return box && toggle?1:0;
        }
        if(wp==166){
            std::vector<reborn::lan::ChatPeer> peers;if(!lanChatDirectory(peers))return 0;
            for(const auto& p:peers)if(p.id==(DWORD)lp){SetEnvironmentVariableW(L"REBORN_SPECIAL_RECIPIENT",wide(p.name).c_str());return 1;}return 0;
        }
        if(wp==168 || wp==169 || wp==170 || wp==171 || wp==172 || wp==174){
            BYTE request[80]={};const WORD codes[]={0x7096,0x7098,0x709a,0x709d,0x7094};
            field<WORD>(request,4)=wp==174?0x7091:codes[wp-168];field<DWORD>(request,28)=(DWORD)lp;
            field<DWORD>(request,32)=wp==171?localUserId:specialState.team;
            if(wp==174){wchar_t name[17]=L"LAN Team QA";GetEnvironmentVariableW(L"REBORN_PAGE_QA_TEAM_NAME",name,_countof(name));text(request+28,ansi(name));}
            if(wp==169)field<DWORD>(request,28)=nativeLanTeamState.offeredTeam;
            sendLocal(nullptr,nullptr,request);return 1;
        }
        if(wp==176){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr;
            BYTE* channel=chat?field<BYTE*>(chat,1252):nullptr,*input=chat?field<BYTE*>(chat,1220):nullptr,*button=chat?field<BYTE*>(chat,1216):nullptr;
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto choose=(DWORD (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetSelectedByData@CDXComboBox@RMDXF@@QAEJPAX@Z");
            auto selected=(void* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedData@CDXComboBox@RMDXF@@QAEPAXXZ");
            auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            if(!channel || !input || !button || !choose || !selected || !set)return 0;
            choose(channel,(void*)8);DWORD value=(DWORD)(ULONG_PTR)selected(channel);bool pressed=false;
            if(value==8 && lp){wchar_t body[512]=L"LAN team QA";GetEnvironmentVariableW(L"REBORN_PAGE_QA_CHAT_BODY",body,_countof(body));set(input,body,false);pressed=qaPressNativeButton(button);}
            fprintf(logFile,"LANTEAMQA chat selected=%lu pressed=%u\n",value,pressed?1u:0u);fflush(logFile);return value==8?1:0;
        }
        if(wp==155){BYTE* tab=qaPageControl(L"FriendAndTeam",L"Tab"),*panel=tab?field<BYTE*>(tab,64):nullptr;
            fprintf(logFile,"SOCIAL qaModal active=%u panel=%p\n",qaPopupActive(panel)?1u:0u,panel);fflush(logFile);return 1;}
        if(wp==154){
            BYTE* popup=qaAchievementPopup(),*name=qaPageControl(L"NewAchievement",L"AchievementName");
            const wchar_t* title=name?field<const wchar_t*>(name,124):nullptr;
            BYTE* animation=popup?field<BYTE*>(popup,224):nullptr;
            fprintf(logFile,"ACHQA probe active=%u popup=%p result=%lu animation=%u start=%.9f title=",qaPopupActive(popup)?1u:0u,popup,
                popup?field<DWORD>(popup,244):0,animation?(unsigned)field<BYTE>(animation,16):0,animation?field<double>(animation,8):0.0);
            if(title)for(const wchar_t* p=title;*p;++p)fprintf(logFile,"%04x",(unsigned)*p);
            fprintf(logFile," unread=");
            {std::lock_guard<std::mutex> lock(accountMutex);for(DWORD code:specialState.achievementUnread)fprintf(logFile,"%lu,",code);}
            fprintf(logFile,"\n");fflush(logFile);return 1;
        }
        if(wp==7){fprintf(logFile,"PAGE account file=%ls created=%d gold=%lu name=%s\n",accountFile.c_str(),characterCreated,accountGold,characterName.c_str());fflush(logFile);}
        if(wp==143 || wp==151){SetEnvironmentVariableA(wp==143?"REBORN_PAGE_QA_MAIL_PAUSE_COMMIT":"REBORN_PAGE_QA_MAIL_PAUSE_SYNC",lp?"1":nullptr);return 1;}
        if(wp==144){
            wchar_t recipient[64]=L"LanChatSeat1",subject[129]=L"跨安装原生邮件",body[4097]=L"中文正文\r\n第二行\t标点 :=,!";
            GetEnvironmentVariableW(L"REBORN_PAGE_QA_MAIL_TO",recipient,_countof(recipient));GetEnvironmentVariableW(L"REBORN_PAGE_QA_MAIL_SUBJECT",subject,_countof(subject));GetEnvironmentVariableW(L"REBORN_PAGE_QA_MAIL_BODY",body,_countof(body));
            BYTE request[124]={};field<WORD>(request,4)=0x4024;text(request+36,ansi(recipient));text(request+64,ansi(subject));text(request+92,ansi(body));sendLocal(nullptr,nullptr,request);return 1;
        }
        if(wp==145 || wp==153){
            BYTE request[112]={};field<WORD>(request,4)=0x7026;field<WORD>(request,28)=4;field<DWORD>(request,32)=wp==153?414017:414013;field<DWORD>(request,36)=(DWORD)lp;
            text(request+40,"");text(request+68,ansi(L"原生跨安装礼物"));sendLocal(nullptr,nullptr,request);return 1;
        }
        if(wp==146){
            auto item=itemCounts.find(414013),specialItem=itemCounts.find(414017);fprintf(logFile,"LANMAIL qa-state gold=%lu spent=%lu outgoing=%u incoming=%u receipts=%u item=%lu specialItem=%lu\n",accountGold,specialState.goldSpent,(unsigned)specialState.lanOutbox.size(),(unsigned)specialState.lanInbox.size(),(unsigned)specialState.receipts.size(),item==itemCounts.end()?0:item->second,specialItem==itemCounts.end()?0:specialItem->second);
            for(const auto& entry:specialState.lanInbox){const auto& m=entry.mail;fprintf(logFile,"LANMAIL qa-row id=%lu from=%lu to=%lu serial=%lu kind=%lu read=%u deleted=%u closed=%u\n",entry.id,m.from,m.to,m.serial,m.kind,(unsigned)specialState.readMail.count(entry.id),(unsigned)specialState.deletedMail.count(entry.id),(unsigned)(m.kind?(specialState.receipts.count(nativeLanReceipt(m))+specialState.deletedGifts.count(nativeLanReceipt(m))):0));}
            fprintf(logFile,"LANMAIL qa-state complete\n");fflush(logFile);return 1;
        }
        if(wp==147){syncNativeLanMail();return 1;}
        if(wp>=148 && wp<=150){BYTE request[40]={};field<WORD>(request,4)=wp==148?0x4021:wp==149?0x4013:0x4014;field<DWORD>(request,28)=(DWORD)lp;sendLocal(nullptr,nullptr,request);return 1;}
        if(wp==129){HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            BYTE* m=manager?manager():nullptr,*first=m?field<BYTE*>(m,524):nullptr,*end=m?field<BYTE*>(m,528):nullptr;
            BYTE* popup=first && end>first?field<BYTE*>(end-4,0):nullptr;
            fprintf(logFile,"MAILQA dialog count=%u type=%lu\n",first && end>=first?(unsigned)(end-first)/4:0,popup?field<DWORD>(popup,8):0);fflush(logFile);return 1;
        }
        if(wp==130){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr;
            BYTE* target=chat?field<BYTE*>(chat,1256):nullptr;HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto choose=(DWORD (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetSelectedByData@CDXComboBox@RMDXF@@QAEJPAX@Z");
            auto selected=(void* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedData@CDXComboBox@RMDXF@@QAEPAXXZ");
            auto item=(BYTE* (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?GetItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@I@Z");
            auto itemData=(void* (__thiscall*)(void*,int))GetProcAddress(gui,"?GetItemData@CDXComboBox@RMDXF@@QAEPAXH@Z");
            BYTE* channel=chat?field<BYTE*>(chat,1252):nullptr;
            if(!target || !choose || !selected || !item || !itemData)return 0;
            if(lp>0)choose(target,(void*)(ULONG_PTR)(DWORD)lp);
            DWORD current=(DWORD)(ULONG_PTR)selected(target);unsigned count=0;
            fprintf(logFile,"CHATUI whisper enabled=%d requested=%lu selected=%lu\n",(field<BYTE>(target,56)&0x20)!=0,(DWORD)lp,current);
            if(channel){fprintf(logFile,"CHATUI channel selected=%lu index=%d\n",(DWORD)(ULONG_PTR)selected(channel),field<int>(channel,144));
                for(unsigned i=0;i<8;++i){BYTE* row=item(channel,i);if(!row)break;const wchar_t* name=field<const wchar_t*>(row,0);
                    fprintf(logFile,"CHATUI channelItem index=%u id=%lu name=",i,(DWORD)(ULONG_PTR)itemData(channel,(int)i));
                    if(name)for(const wchar_t* p=name;*p;++p)fprintf(logFile,"%04x",(unsigned)*p);fprintf(logFile,"\n");}}
            if(item)for(;count<64;++count){BYTE* row=item(target,count);if(!row)break;const wchar_t* name=field<const wchar_t*>(row,0);
                fprintf(logFile,"CHATUI whisperItem index=%u id=%lu name=",count,(DWORD)(ULONG_PTR)itemData(target,(int)count));
                if(name)for(const wchar_t* p=name;*p;++p)fprintf(logFile,"%04x",(unsigned)*p);fprintf(logFile,"\n");}
            fprintf(logFile,"CHATUI whisperCount=%u captured=%d revision=%u\n",count,qaPageCapture()?1:0,lanWhisperRevision);fflush(logFile);return 1;
        }
        if(wp==131){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr;HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            BYTE* target=chat?field<BYTE*>(chat,1256):nullptr,*channel=chat?field<BYTE*>(chat,1252):nullptr;
            BYTE* input=chat?field<BYTE*>(chat,1220):nullptr,*send=chat?field<BYTE*>(chat,1216):nullptr;
            auto choose=(DWORD (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetSelectedByData@CDXComboBox@RMDXF@@QAEJPAX@Z");
            auto selected=(void* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedData@CDXComboBox@RMDXF@@QAEPAXXZ");
            auto selectIndex=(DWORD (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?SetSelectedByIndex@CDXComboBox@RMDXF@@QAEJI@Z");
            auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            if(!target || !channel || !input || !send || !choose || !selected || !selectIndex || !set || !click || lp<=0)return 0;
            DWORD targetId=(DWORD)lp;selectIndex(channel,1);choose(target,(void*)(ULONG_PTR)targetId);
            int channelIndex=field<int>(channel,144);DWORD selectedTarget=(DWORD)(ULONG_PTR)selected(target);
            fprintf(logFile,"CHATUI sendPrep channelIndex=%d privateLabel=B1 target=%lu input=%p button=%p\n",channelIndex,selectedTarget,input,send);fflush(logFile);
            if(channelIndex!=1 || selectedTarget!=targetId)return 0;
            wchar_t body[512]=L"Native whisper selector QA";GetEnvironmentVariableW(L"REBORN_PAGE_QA_CHAT_BODY",body,_countof(body));
            set(input,body,false);click(send);fprintf(logFile,"CHATUI nativeSend channel=%lu target=%lu textLength=%u\n",(DWORD)(ULONG_PTR)selected(channel),(DWORD)(ULONG_PTR)selected(target),(unsigned)wcslen(body));fflush(logFile);return 1;
        }
        if(wp==132){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr;
            BYTE* first=chat?field<BYTE*>(chat,1516):nullptr;BYTE* last=chat?field<BYTE*>(chat,1520):nullptr;
            unsigned count=first && last>=first?(unsigned)(last-first)/12:0;
            fprintf(logFile,"CHATUI history count=%u\n",count);
            for(unsigned i=0;i<count;++i){BYTE* row=first+i*12;const wchar_t* text=field<const wchar_t*>(row,0);
                fprintf(logFile,"CHATUI historyRow index=%u utf16=",i);if(text)for(const wchar_t* p=text;*p;++p)fprintf(logFile,"%04x",(unsigned)*p);fprintf(logFile,"\n");}
            fflush(logFile);return chat?1:0;
        }
        if(wp==133){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr;
            BYTE* target=chat?field<BYTE*>(chat,1256):nullptr,*channel=chat?field<BYTE*>(chat,1252):nullptr;
            BYTE* nativeChat=field<BYTE*>(va(0x536818),0);
            BYTE* privateLobby=app?field<BYTE*>(app,9240):nullptr,*privateBattle=app?field<BYTE*>(app,9272):nullptr;
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto choose=(DWORD (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetSelectedByData@CDXComboBox@RMDXF@@QAEJPAX@Z");
            auto selected=(void* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedData@CDXComboBox@RMDXF@@QAEPAXXZ");
            auto selectIndex=(DWORD (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?SetSelectedByIndex@CDXComboBox@RMDXF@@QAEJI@Z");
            if(!target || !channel || !choose || !selected || !selectIndex || lp<=0)return 0;
            selectIndex(channel,1);choose(target,(void*)(ULONG_PTR)(DWORD)lp);
            DWORD targetId=(DWORD)(ULONG_PTR)selected(target),channelValue=(DWORD)(ULONG_PTR)selected(channel);
            DWORD mode=nativeChat?field<DWORD>(nativeChat,1288):0xffffffff;
            BYTE* historyProxy=nativeChat?field<BYTE*>(nativeChat,1512):nullptr;
            BYTE* historyFirst=nativeChat?field<BYTE*>(nativeChat,1516):nullptr;
            BYTE* historyLast=nativeChat?field<BYTE*>(nativeChat,1520):nullptr;
            fprintf(logFile,"CHATUI receivePrep view=%p native=%p same=%d mode=%lu channelIndex=%d channel=%lu target=%lu filterPrivateLobby=%u filterPrivateBattle=%u historyFirst=%p historyLast=%p\n",
                chat,nativeChat,chat==nativeChat,mode,field<int>(channel,144),channelValue,targetId,
                privateLobby?(field<BYTE>(privateLobby,58)&8?1u:0u):0xffffffffu,
                privateBattle?(field<BYTE>(privateBattle,58)&8?1u:0u):0xffffffffu,historyFirst,historyLast);
            fprintf(logFile,"CHATUI historyStorage proxy=%p begin=%p end=%p\n",historyProxy,historyFirst,historyLast);
            BYTE* history=nativeChat?field<BYTE*>(nativeChat,1264):nullptr,*profile=field<BYTE*>(va(0x539670),0);
            bool blocked=profile?((bool (__thiscall*)(void*,DWORD))va(0x426b40))(profile,(DWORD)lp):false;
            fprintf(logFile,"CHATUI receiveState historyTemplate=%lu historyType=%lu historyFlags=%u nativeBlocked=%d localId=%lu\n",
                history?field<DWORD>(history,52):0,history?field<DWORD>(history,8):0,history?(unsigned)field<BYTE>(history,56):0,blocked?1:0,profile?field<DWORD>(profile,4):0);
            fflush(logFile);return field<int>(channel,144)==1 && targetId==(DWORD)lp?1:0;
        }
        if(wp==134){
            bool achievementActive=qaPopupActive(qaAchievementPopup());
            bool lobbyActive=qaPopupActive(qaRootPanel(5));
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr,*history=chat?field<BYTE*>(chat,1264):nullptr;
            auto get=(BYTE* (__thiscall*)(void*,unsigned))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetControlByIndex@CDXPanel@RMDXF@@QBEPAVCDXControl@2@I@Z");
            auto location=(void (__thiscall*)(void*,LONG&,LONG&))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetAbsoluteLocation@CDXPanel@RMDXF@@QBEXAAJ0@Z");
            if(history && location){LONG x=0,y=0;BYTE* parent=field<BYTE*>(history,64);if(parent)location(parent,x,y);
                RECT area=field<RECT>(history,28);OffsetRect(&area,x,y);
                fprintf(logFile,"CHATUI historyRect=%ld,%ld,%ld,%ld\n",area.left,area.top,area.right,area.bottom);}
            if(history && get)for(unsigned i=0;i<100;++i){BYTE* row=get(history,i);if(!row)break;RECT rect=field<RECT>(row,28);
                const wchar_t* text=field<const wchar_t*>(row,124);
                fprintf(logFile,"CHATUI visibleRow index=%u rect=%ld,%ld,%ld,%ld utf16=",i,rect.left,rect.top,rect.right,rect.bottom);
                if(text)for(const wchar_t* p=text;*p;++p)fprintf(logFile,"%04x",(unsigned)*p);fprintf(logFile,"\n");
                if(location){LONG x=0,y=0;BYTE* parent=field<BYTE*>(row,64);if(parent)location(parent,x,y);OffsetRect(&rect,x,y);
                    fprintf(logFile,"CHATUI visibleBounds index=%u rect=%ld,%ld,%ld,%ld\n",i,rect.left,rect.top,rect.right,rect.bottom);}}
            fprintf(logFile,"CHATUI frame ready=%d achievementActive=%d lobbyActive=%d tick=%lu\n",history?1:0,achievementActive?1:0,lobbyActive?1:0,GetTickCount());
            fflush(logFile);return history && !achievementActive && !lobbyActive?1:0;
        }
        if(wp==138){
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            BYTE* m=manager?manager():nullptr,*first=m?field<BYTE*>(m,524):nullptr,*end=m?field<BYTE*>(m,528):nullptr;
            BYTE* popup=first && end>first?field<BYTE*>(end-4,0):nullptr;
            fprintf(logFile,"PVEUI popup id=%lu type=%lu count=%u lobbyActive=%d achievementActive=%d\n",popup?field<DWORD>(popup,4):0,popup?field<DWORD>(popup,8):0,
                first && end>=first?(unsigned)(end-first)/4:0,qaPopupActive(qaRootPanel(5))?1:0,qaPopupActive(qaAchievementPopup())?1:0);fflush(logFile);return 1;
        }
        if(wp==137){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr;if(!chat)return 0;
            auto nativeClock=field<long (__cdecl*)()>(va(0x4f4624),0);
            if(!nativeClock)return 0;
            wchar_t body[512]=L"Native public chat QA";GetEnvironmentVariableW(L"REBORN_PAGE_QA_CHAT_BODY",body,_countof(body));
            const wchar_t* previous=field<const wchar_t*>(chat,1292);bool same=previous && !wcscmp(previous,body);
            DWORD elapsed=(DWORD)nativeClock()-field<DWORD>(chat,1496),limit=field<DWORD>(chat,1500);
            if(same && limit<5000)limit=5000;
            fprintf(logFile,"CHATUI sendGuard elapsed=%lu limit=%lu wait=%lu sameBody=%d repeats=%lu\n",elapsed,limit,elapsed<limit?limit-elapsed:0,same?1:0,field<DWORD>(chat,1504));fflush(logFile);return 1;
        }
        if(wp==136){
            // Exercise the first channel in its real context (lobby or room).
            // Route selection and input validation still run in the retail UI.
            BYTE* app=field<BYTE*>(va(0x53966c),0),*chat=app?app+6104:nullptr;
            BYTE* channel=chat?field<BYTE*>(chat,1252):nullptr,*input=chat?field<BYTE*>(chat,1220):nullptr,*button=chat?field<BYTE*>(chat,1216):nullptr;
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto select=(DWORD (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?SetSelectedByIndex@CDXComboBox@RMDXF@@QAEJI@Z");
            auto item=(BYTE* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@XZ");
            auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            if(!channel || !input || !button || !select || !item || !set || lp<0 || lp>1)return 0;
            select(channel,0);BYTE* row=item(channel);const wchar_t* label=row?field<const wchar_t*>(row,0):nullptr;
            fprintf(logFile,"CHATUI publicChannel hasRoom=%d index=%d label=",hasRoom,field<int>(channel,144));
            if(label)for(const wchar_t* p=label;*p;++p)fprintf(logFile,"%04x",(unsigned)*p);fprintf(logFile,"\n");fflush(logFile);
            if(!label || field<int>(channel,144)!=0)return 0;
            if(lp==0)return 1;
            wchar_t body[512]=L"Native public chat QA";GetEnvironmentVariableW(L"REBORN_PAGE_QA_CHAT_BODY",body,_countof(body));
            set(input,body,false);bool pressed=qaPressNativeButton(button);
            const wchar_t* remaining=field<const wchar_t*>(input,124);
            fprintf(logFile,"CHATUI publicSend pressed=%d hasRoom=%d textLength=%u inputEmpty=%d\n",pressed?1:0,hasRoom,(unsigned)wcslen(body),!remaining || !*remaining);fflush(logFile);return pressed?1:0;
        }
        if(wp==135){
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            BYTE* m=manager?manager():nullptr,*first=m?field<BYTE*>(m,524):nullptr,*end=m?field<BYTE*>(m,528):nullptr;
            if(lp==1){bool closed=!qaPopupActive(qaRootPanel(5));fprintf(logFile,"CHATUI lobbyDialog closed=%d\n",closed?1:0);fflush(logFile);return closed?1:0;}
            BYTE* popup=first && end>first?field<BYTE*>(end-4,0):nullptr;
            if(!popup){fprintf(logFile,"CHATUI lobbyDialog absent=1\n");fflush(logFile);return 1;}
            if(field<DWORD>(popup,4)!=5 || field<DWORD>(popup,8)!=22)return 0;
            // Runtime children and retail constructors identify the lobby rows
            // as RadioButton (8); child ID 1 is a Button (5). Its native Space
            // key-up updates the radio group and emits the selection event.
            auto get=(BYTE* (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?GetControlByIndex@CDXPanel@RMDXF@@QBEPAVCDXControl@2@I@Z");
            BYTE* radio=nullptr;
            if(get)for(unsigned i=0;i<64;++i){BYTE* child=get(popup,i);if(!child)break;DWORD type=field<DWORD>(child,8);
                fprintf(logFile,"CHATUI lobbyChild index=%u id=%lu type=%lu ptr=%p\n",i,field<DWORD>(child,4),type,child);
                if(!radio && type==8 && (field<BYTE>(child,56)&0x21)==0x21)radio=child;}
            bool chosen=radio && (field<BYTE>(radio,58)&8)!=0;
            if(radio && !chosen){
                auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");
                auto key=(bool (__thiscall*)(void*,UINT,UINT,LPARAM))GetProcAddress(gui,"?HandleKey@CDXRadioButton@RMDXF@@UAE_NIIJ@Z");
                if(focus && key){focus(popup,radio);key(radio,WM_KEYDOWN,VK_SPACE,1);key(radio,WM_KEYUP,VK_SPACE,0xc0000001);}
                chosen=(field<BYTE>(radio,58)&8)!=0;
            }
            fprintf(logFile,"CHATUI lobbySelection radio=%p id=%lu chosen=%d\n",radio,radio?field<DWORD>(radio,4):0,chosen?1:0);
            fflush(logFile);
            BYTE* confirm=field<BYTE*>(popup,228),*cancel=field<BYTE*>(popup,232);
            bool pressed=chosen && confirm && cancel && field<DWORD>(confirm,8)==5 && qaPressNativeButton(confirm);
            fprintf(logFile,"CHATUI lobbyDialog id=%lu type=%lu confirm=%d remaining=%u\n",field<DWORD>(popup,4),field<DWORD>(popup,8),pressed?1:0,
                field<BYTE*>(m,524) && field<BYTE*>(m,528)>=field<BYTE*>(m,524)?(unsigned)(field<BYTE*>(m,528)-field<BYTE*>(m,524))/4:0);
            bool closed=!qaPopupActive(popup);
            fprintf(logFile,"CHATUI lobbyDialog closed=%d\n",closed?1:0);
            fflush(logFile);return pressed && closed?1:0;
        }
        if(wp==126 || wp==127){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*body=app?field<BYTE*>(app+9640,88):nullptr;
            if(!body){fprintf(logFile,"MAILQA detail missing=1\n");fflush(logFile);return 0;}
            BYTE* scroll=field<BYTE*>(body,376);
            if(wp==127){
                // Dispatch the actual IMETextArea override, which synchronizes
                // its viewport with the scrollbar; the base method does not.
                auto mouse=(bool (__thiscall*)(void*,UINT,const POINT&,UINT,LPARAM))(*(void***)body)[5];
                if(!scroll || !mouse || (lp!=1 && lp!=-1))return 0;
                // Retail has no arrow textures. Click its visible track.
                RECT track=field<RECT>(scroll,156),thumb=field<RECT>(scroll,172);
                POINT point={(thumb.left+thumb.right)/2,lp>0?min(track.bottom-1,thumb.bottom+1):max(track.top,thumb.top-1)};
                // With a long body, integer pixel rounding can put the thumb
                // at the track's top while the logical position is still 1.
                // The track has no exposed pixel above it. Drag the actual
                // thumb to the end instead; never assign its stored position.
                bool drag=lp<0 && thumb.top<=track.top && field<LONG>(scroll,188)>0;
                if(drag)point.y=(thumb.top+thumb.bottom)/2;
                bool down=mouse(body,WM_LBUTTONDOWN,point,MK_LBUTTON,0);
                if(drag){point.y=track.top-(thumb.bottom-thumb.top);mouse(body,WM_MOUSEMOVE,point,MK_LBUTTON,0);}
                mouse(body,WM_LBUTTONUP,point,0,0);
                fprintf(logFile,"MAILQA scrolled direction=%ld accepted=%d top=%ld point=%ld,%ld drag=%d\n",(long)lp,down?1:0,field<LONG>(scroll,188),point.x,point.y,drag?1:0);fflush(logFile);return down?1:0;
            }
            BYTE** first=field<BYTE**>(body,364),**end=field<BYTE**>(body,368);
            unsigned count=first && end>=first?(unsigned)(end-first):0;
            RECT rect=field<RECT>(body,128);int pitch=field<short>(body,354),top=field<int>(body,304);
            fprintf(logFile,"MAILQA detail type=%lu visible=%d lines=%u top=%d pitch=%d rect=%ld,%ld,%ld,%ld max=%lu readOnly=%d scroll=%d position=%ld pageSize=%ld limit=%ld\n",
                field<DWORD>(body,8),field<BYTE>(body,56)&1,count,top,pitch,rect.left,rect.top,rect.right,rect.bottom,field<DWORD>(body,356),field<BYTE>(body,312)&4?1:0,
                scroll?1:0,scroll?field<LONG>(scroll,188):0,scroll?field<LONG>(scroll,192):0,scroll?field<LONG>(scroll,200):0);
            for(unsigned i=0;i<count;++i){const wchar_t* text=first[i]?field<const wchar_t*>(first[i],0):nullptr;
                int bytes=text?WideCharToMultiByte(CP_UTF8,0,text,-1,nullptr,0,nullptr,nullptr):0;std::string utf8(bytes?bytes:1,'\0');
                if(bytes)WideCharToMultiByte(CP_UTF8,0,text,-1,utf8.data(),bytes,nullptr,nullptr);
                fprintf(logFile,"MAILQA detailLine index=%u text=",i);for(int j=0;j<bytes-1;++j)fprintf(logFile,"%02x",(unsigned char)utf8[j]);fprintf(logFile,"\n");}
            for(unsigned i=0;i<2;++i){const auto& layout=nativeMailDetailLayouts[i];
                fprintf(logFile,"MAILQA detailLabel index=%u valid=%d fullChars=%u displayChars=%u width=%d pixels=%d\n",i,layout.valid?1:0,(unsigned)layout.text.size(),(unsigned)layout.display.size(),layout.width,layout.pixels);}
            fprintf(logFile,"MAILQA detail complete=%u\n",count);fflush(logFile);return 1;
        }
        if(wp==123 || wp==124 || wp==125){
            BYTE* app=field<BYTE*>(va(0x53966c),0);if(!app)return 0;BYTE* mail=app+9640;
            if(wp==124){field<DWORD>(mail,104)=(DWORD)lp*8;nativeMailPage(mail,nullptr);return 1;}
            if(wp==125){HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
                auto get=(BYTE* (__thiscall*)(void*,LONG))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
                BYTE* panel=field<BYTE*>(mail,16),*label=get && panel?get(panel,27488):nullptr;
                const wchar_t* text=label?field<const wchar_t*>(label,124):nullptr;
                fprintf(logFile,"MAILQA pager present=%d visible=%d type=%lu text=%ls\n",label?1:0,label?(field<BYTE>(label,56)&1):0,label?field<DWORD>(label,8):0,text?text:L"");fflush(logFile);return 1;}
            BYTE* first=field<BYTE*>(mail,68),*last=field<BYTE*>(mail,72);
            DWORD count=first && last>=first?(DWORD)(last-first)/156:0;
            auto hash=[](const std::string& value){ULONGLONG result=14695981039346656037ULL;
                for(unsigned char ch:value){result^=ch;result*=1099511628211ULL;}return result;};
            fprintf(logFile,"MAILQA vector count=%lu\n",count);
            for(DWORD i=0;i<count;++i){BYTE* row=first+156*i;auto subject=readText(row+36),body=readText(row+64);
                fprintf(logFile,"MAILQA row index=%lu id=%lu from=%lu to=%lu subjectBytes=%u bodyBytes=%u subjectHash=%016llx bodyHash=%016llx flags=%u time=%lu\n",
                    i,field<DWORD>(row,140),field<DWORD>(row,92),field<DWORD>(row,124),(unsigned)subject.size(),(unsigned)body.size(),hash(subject),hash(body),field<WORD>(row,144),field<DWORD>(row,148));}
            fprintf(logFile,"MAILQA vector complete=%lu\n",count);fflush(logFile);return 1;
        }
        if(wp==122){
            BYTE* app=field<BYTE*>(va(0x53966c),0),*control=app?field<BYTE*>(app+8344,20):nullptr;
            if(!control)return 0;
            BYTE* element=field<BYTE*>(field<BYTE*>(control,72),0);
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto getFont=(BYTE* (__thiscall*)(void*,int))GetProcAddress(gui,"?GetFont@CDXPanel@RMDXF@@QAEPAUDXFontNode@2@H@Z");
            BYTE* font=getFont?getFont(field<BYTE*>(control,64),field<int>(element,0)):nullptr;
            void* dxfont=font?field<void*>(font,12):nullptr;if(!dxfont)return 0;
            void** table=*(void***)dxfont;TEXTMETRICW metrics={};
            bool ok=((BOOL (WINAPI*)(void*,TEXTMETRICW*))table[7])(dxfont,&metrics)!=0;
            const wchar_t* text=field<const wchar_t*>(control,124);RECT rect=field<RECT>(control,28),measure=rect;
            auto draw=(int (WINAPI*)(void*,void*,const wchar_t*,int,RECT*,DWORD,DWORD))table[15];
            int height=draw(dxfont,nullptr,text,-1,&measure,field<DWORD>(element,4)|DT_CALCRECT,0xffffffff);
            RECT leadingMeasure=rect;int leadingHeight=draw(dxfont,nullptr,text,-1,&leadingMeasure,field<DWORD>(element,4)|DT_EXTERNALLEADING|DT_CALCRECT,0xffffffff);
            RECT one={0,0,400,500},two=one;draw(dxfont,nullptr,L"Ag国",-1,&one,DT_CALCRECT,0xffffffff);draw(dxfont,nullptr,L"Ag国\nAg国",-1,&two,DT_CALCRECT,0xffffffff);
            fprintf(logFile,"LAYOUT type=%lu id=%lu rect=%ld,%ld,%ld,%ld format=%lu fontHeight=%ld metricOk=%d tmHeight=%ld leading=%ld measured=%d withLeading=%d single=%ld double=%ld text=",field<DWORD>(control,8),field<DWORD>(control,4),rect.left,rect.top,rect.right,rect.bottom,field<DWORD>(element,4),font?field<LONG>(font,20):0,ok?1:0,metrics.tmHeight,metrics.tmExternalLeading,height,leadingHeight,one.bottom-one.top,two.bottom-two.top);
            int count=text?WideCharToMultiByte(CP_UTF8,0,text,-1,nullptr,0,nullptr,nullptr):0;std::string utf8(count?count:1,'\0');if(count)WideCharToMultiByte(CP_UTF8,0,text,-1,utf8.data(),count,nullptr,nullptr);for(int i=0;i<count-1;++i)fprintf(logFile,"%02x",(unsigned char)utf8[i]);
            int widest=0;std::wstring rendered;for(const auto& line:achievementLayout.lines){if(line.width>widest)widest=line.width;rendered+=line.text;}
            auto compact=[](const std::wstring& input){std::wstring output;for(wchar_t ch:input)if(ch!=L'\r' && ch!=L'\n' && ch!=L' ')output+=ch;return output;};
            fprintf(logFile," layoutValid=%d layoutLines=%u pitch=%d ink=%d bottom=%d limit=%d maxWidth=%d complete=%d\n",achievementLayout.valid?1:0,(unsigned)achievementLayout.lines.size(),achievementLayout.pitch,achievementLayout.ink,achievementLayout.bottom,achievementLayout.limit,widest,text && achievementLayout.text==text && compact(rendered)==compact(text)?1:0);
            for(unsigned i=0;i<achievementLayout.lines.size();++i){const auto& line=achievementLayout.lines[i];fprintf(logFile,"LAYOUTLINE index=%u y=%d width=%d utf16=",i,line.y,line.width);for(wchar_t ch:line.text)fprintf(logFile,"%04x",(unsigned)ch);fprintf(logFile,"\n");}
            fflush(logFile);return 1;
        }
        if(wp>=117 && wp<=121){
            char enabled[2];if(!GetEnvironmentVariableA("REBORN_PAGE_QA_PROGRESS",enabled,sizeof(enabled)) || !characterCreated || matchRunning)return 0;
            BYTE* app=field<BYTE*>(va(0x53966c),0),*profile=field<BYTE*>(va(0x539670),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");if(!app || !profile || !gui)return 0;
            BYTE* own=app+8344;
            if(wp==117){std::lock_guard<std::mutex> lock(accountMutex);
                fprintf(logFile,"PROGRESS xp=%lu gold=%lu level=%d spent=%lu current=%lu best=%lu profileSpent=%lu profileBest=%lu checkedSpent=%lu checkedBest=%lu",accountExperience,accountGold,nativeAccountLevel(accountExperience),specialState.goldSpent,specialState.combat.winStreak,specialState.combat.bestWinStreak,field<DWORD>(profile,188),field<DWORD>(profile,196),field<DWORD>(own,296),field<DWORD>(own,292));
                for(int offset:{20,24}){BYTE* label=field<BYTE*>(own,offset);const wchar_t* value=label?field<const wchar_t*>(label,124):nullptr;
                    int count=value?WideCharToMultiByte(CP_UTF8,0,value,-1,nullptr,0,nullptr,nullptr):0;std::string utf8(count?count:1,'\0');if(count)WideCharToMultiByte(CP_UTF8,0,value,-1,utf8.data(),count,nullptr,nullptr);
                    fprintf(logFile," %s=",offset==20?"description":"display");for(int i=0;i<count-1;++i)fprintf(logFile,"%02x",(unsigned char)utf8[i]);}
                fprintf(logFile,"\n");fflush(logFile);return 1;}
            if(wp==118){static reborn::Profile fixture;
                if(lp<0 || lp>3)return 0;
                if(lp!=3){fixture.mode=6;fixture.session=L"PageQA-Progress-"+std::to_wstring(GetTickCount64());reborn::BattleStats stats;stats.valid=1;stats.mode=6;stats.games=1;stats.wins=lp==1?1:0;stats.outcome=(DWORD)lp;
                    std::wstring result=L"[Result]\r\nSession="+fixture.session+L"\r\nComplete=1\r\nExperience=1\r\nGold=0\r\n"+reborn::battleStatsText(stats);
                    if(!reborn::atomicText(accountFile+L".match.ini.result.ini",result))return 0;}
                bool committed=commitNativeSettlement(fixture,accountFile+L".match.ini",1,0);
                fprintf(logFile,"PROGRESS settlement fixture=%d outcome=%ld session=%ls source=result-shaped-qa\n",committed?1:0,(long)lp,fixture.session.c_str());fflush(logFile);return committed?1:0;}
            if(wp==119){auto item=nativeShopItem((DWORD)lp);if(!item)return 0;BYTE request[40]={};field<WORD>(request,4)=0x7023;field<WORD>(request,28)=item->group<=2?WORD(3-item->group):WORD(item->group);field<DWORD>(request,32)=(DWORD)lp;
                sendLocal(nullptr,nullptr,request);fprintf(logFile,"PROGRESS original purchase requested item=%lu\n",(DWORD)lp);fflush(logFile);return 1;}
            if(wp==120){progressAchievementTick();fprintf(logFile,"PROGRESS deferred evaluator ticked\n");fflush(logFile);return 1;}
            if(wp==121){BYTE* rows=field<BYTE*>(app,9596),*end=field<BYTE*>(app,9600);int index=-1,i=0;
                for(BYTE* row=rows;row && row<end;row+=48,++i)if(field<DWORD>(row,4)==(DWORD)lp){index=i;break;}if(index<0)return 0;
                auto emit=(void (__thiscall*)(void*,UINT,bool,void*))GetProcAddress(gui,"?SendEvent@CDXPanel@RMDXF@@QAEXI_NPAVCDXControl@2@@Z");
                auto select=(void (__thiscall*)(void*,int))GetProcAddress(gui,"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");
                BYTE* spin=field<BYTE*>(own,12),*list=field<BYTE*>(own,16);if(!emit || !select || !spin || !list)return 0;
                DWORD desired=1+index/12;for(int steps=0;field<DWORD>(own,236)!=desired && steps<16;++steps){DWORD before=field<DWORD>(own,236);emit(field<BYTE*>(spin,64),before<desired?2818:2817,true,spin);if(before==field<DWORD>(own,236))return 0;}
                select(list,index%12);emit(field<BYTE*>(list,64),1794,true,list);
                fprintf(logFile,"PROGRESS original selection code=%lu page=%lu row=%d\n",(DWORD)lp,field<DWORD>(own,236),index%12);fflush(logFile);return 1;}
        }
        if(wp>=111 && wp<=116) {
            BYTE* app=field<BYTE*>(va(0x53966c),0),*profile=field<BYTE*>(va(0x539670),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            if(!app || !profile || !gui)return 0;BYTE* own=app+8344;
            if(wp==111){
                std::lock_guard<std::mutex> lock(accountMutex);BYTE* panel=field<BYTE*>(own,4),*list=field<BYTE*>(own,16);
                BYTE* honour=qaRootPanel(8);
                auto earned=readText(profile+120),unread=readText(profile+148);auto label=[](BYTE* c)->const wchar_t*{return c && field<const wchar_t*>(c,124)?field<const wchar_t*>(c,124):L"";};
                fprintf(logFile,"ACHQA status ready=%d visible=%d page=%lu stars=%lu earned=",list && panel?1:0,qaPopupActive(honour)?1:0,field<DWORD>(own,236),field<DWORD>(profile,48));
                for(unsigned char ch:earned)fprintf(logFile,"%02x",ch);fprintf(logFile," unread=");for(unsigned char ch:unread)fprintf(logFile,"%02x",ch);
                BYTE* popupName=qaPageControl(L"NewAchievement",L"AchievementName");const wchar_t* title=label(popupName);BYTE* popup=qaAchievementPopup();
                int length=WideCharToMultiByte(CP_UTF8,0,title,-1,nullptr,0,nullptr,nullptr);std::string utf8(length?length:1,'\0');if(length)WideCharToMultiByte(CP_UTF8,0,title,-1,utf8.data(),length,nullptr,nullptr);
                fprintf(logFile," popupVisible=%d popupUtf8=",qaPopupActive(popup)?1:0);for(int i=0;i<length-1;++i)fprintf(logFile,"%02x",(unsigned char)utf8[i]);
                fprintf(logFile," rootEarned=%d\n",!earned.empty() && (earned[0]&2)?1:0);
                BYTE* modeFirst=field<BYTE*>(profile,440),*modeEnd=field<BYTE*>(profile,444);
                fprintf(logFile,"ACHQA combat modes=%u checkedGames=%lu savedGames=%lu\n",modeFirst && modeEnd>=modeFirst?(unsigned)(modeEnd-modeFirst)/32:0,field<DWORD>(own,240),specialState.combat.modes.count(6)?specialState.combat.modes.at(6).games:0);
                for(BYTE* row=modeFirst;row && row<modeEnd;row+=32)fprintf(logFile,"ACHQA mode kind=%lu games=%lu wins=%lu kills=%lu\n",field<DWORD>(row,4),field<DWORD>(row,16),field<DWORD>(row,12),field<DWORD>(row,20));
                if(lp){BYTE* first=field<BYTE*>(app,9596),*end=field<BYTE*>(app,9600),*conditions=field<BYTE*>(app,9612),*conditionsEnd=field<BYTE*>(app,9616);
                    fprintf(logFile,"ACHQA catalog rows=%u conditions=%u\n",first && end>=first?(unsigned)(end-first)/48:0,conditions && conditionsEnd>=conditions?(unsigned)(conditionsEnd-conditions)/24:0);
                    DWORD i=0;for(BYTE* row=first;row && row<end;row+=48,++i){BYTE* condition=conditions && conditions+24*(i+1)<=conditionsEnd?conditions+24*i:nullptr;
                        fprintf(logFile,"ACHQA row index=%lu code=%lu kind=%lu stars=%lu prerequisite=%lu threshold=%lu\n",field<DWORD>(row,0),field<DWORD>(row,4),field<DWORD>(row,8),field<DWORD>(row,44),field<DWORD>(row,36),condition?field<DWORD>(condition,12):0xffffffffu);}}
                fflush(logFile);return list && panel?1:0;
            }
            if(wp==112){BYTE* tab=qaPageControl(L"Honour",L"MainTab");
                BYTE* honour=qaRootPanel(8);
                auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
                auto pop=(DWORD (__thiscall*)(void*,void*,bool,void*))GetProcAddress(gui,"?PopPanel@CDXGUIManager@RMDXF@@QAEKPAVCDXPopupPanel@2@_NPAX@Z");
                auto choose=(void (__thiscall*)(void*,int,bool))GetProcAddress(gui,"?SetLastClickedIndex@CDXTabIcon@RMDXF@@QAEXH_N@Z");
                if(!tab || !honour || !choose || !manager || !pop)return 0;
                fprintf(logFile,"ACHQA roots honour=%p id=%lu tabParent=%p notification=%p\n",honour,field<DWORD>(honour,4),field<BYTE*>(tab,64),qaAchievementPopup());fflush(logFile);
                choose(tab,2,true);fprintf(logFile,"ACHQA opened request original root=8 tab=2\n");fflush(logFile);
                if(!qaPopupActive(honour))pop(manager(),honour,true,nullptr);
                fprintf(logFile,"ACHQA opening callback returned tab=2\n");fflush(logFile);return 1;}
            if(wp==113){BYTE* list=field<BYTE*>(own,16);
                auto select=(void (__thiscall*)(void*,int))GetProcAddress(gui,"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");
                auto emit=(void (__thiscall*)(void*,UINT,bool,void*))GetProcAddress(gui,"?SendEvent@CDXPanel@RMDXF@@QAEXI_NPAVCDXControl@2@@Z");
                if(!list || !select || !emit || lp<0 || lp>=12)return 0;select(list,(int)lp);emit(field<BYTE*>(list,64),1794,true,list);
                fprintf(logFile,"ACHQA selected original row=%ld\n",(long)lp);fflush(logFile);return 1;}
            if(wp==114){BYTE request[40]={};field<WORD>(request,4)=0x7055;field<DWORD>(request,28)=(DWORD)lp;sendLocal(nullptr,nullptr,request);
                fprintf(logFile,"ACHQA repeated verify code=%lu\n",(DWORD)lp);fflush(logFile);return 1;}
            if(wp==116){checkCombatAchievements();fprintf(logFile,"ACHQA original settlement combat checker executed\n");fflush(logFile);return 1;}
        }
        if(wp>=100 && wp<=110) {
            BYTE* app=field<BYTE*>(va(0x53966c),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            BYTE* mail=app+9640;BYTE* achievement=app+5232;
            auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            auto area=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXTextArea@RMDXF@@QAEXPB_W_N@Z");
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            if(wp==110){BYTE* panel=field<BYTE*>(mail,4);auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");BYTE* m=manager();
                bool ready=panel && field<BYTE*>(panel,196)==va(0x433810) && field<BYTE*>(panel,192)==mail && (field<BYTE*>(m,512) || field<BYTE*>(m,516));
                fprintf(logFile,"MAIL ready=%d panel=%p handler=%p context=%p root=%p active=%p\n",ready,panel,panel?field<void*>(panel,196):nullptr,panel?field<void*>(panel,192):nullptr,field<void*>(m,512),field<void*>(m,516));fflush(logFile);return ready?1:0;}
            if(wp==101){BYTE* subject=field<BYTE*>(mail,136);BYTE* body=field<BYTE*>(mail,140);BYTE* send=field<BYTE*>(mail,128);
                if(!subject || !body || !send || !set || !area || !click)return 0;
                set(subject,L"Native room mail QA",false);area(body,L"Native mail body QA",false);click(send);return 1;}
            if(wp==102){auto close=(void (__thiscall*)(void*,UINT,bool,bool))GetProcAddress(gui,"?Return@CDXPopupPanel@RMDXF@@QAEXK_N0@Z");
                BYTE* panel=field<BYTE*>(lp?achievement:mail,4);if(panel && close && qaPopupActive(panel))close(panel,2,true,false);return panel && close?1:0;}
            if(wp==103){auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
                auto pop=(DWORD (__thiscall*)(void*,void*,bool,void*))GetProcAddress(gui,"?PopPanel@CDXGUIManager@RMDXF@@QAEKPAVCDXPopupPanel@2@_NPAX@Z");
                auto choose=(void (__thiscall*)(void*,int,bool))GetProcAddress(gui,"?SetLastClickedIndex@CDXTabIcon@RMDXF@@QAEXH_N@Z");
                BYTE* tab=field<BYTE*>(mail,12);BYTE* panel=field<BYTE*>(mail,4);
                fprintf(logFile,"MAIL open tab=%p panel=%p\n",tab,panel);fflush(logFile);
                if(!tab || !panel || !manager || !pop || !choose)return 0;choose(tab,0,false);pop(manager(),panel,true,nullptr);return 1;}
            if(wp==105){BYTE* list=field<BYTE*>(mail,28);
                auto select=(void (__thiscall*)(void*,int))GetProcAddress(gui,"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");
                auto emit=(void (__thiscall*)(void*,UINT,bool,void*))GetProcAddress(gui,"?SendEvent@CDXPanel@RMDXF@@QAEXI_NPAVCDXControl@2@@Z");
                if(!list || !select || !emit)return 0;select(list,(int)lp);emit(field<BYTE*>(list,64),1794,true,list);return 1;}
            if(wp==106){BYTE* button=field<BYTE*>(mail,96);if(button && click)click(button);return button && click?1:0;}
            if(wp==107 || wp==108){BYTE* button=field<BYTE*>(mail,wp==107?100:lp?116:112);if(button && click)click(button);return button && click?1:0;}
            if(wp==109){BYTE* list=field<BYTE*>(mail,28);BYTE** first=list?field<BYTE**>(list,440):nullptr;BYTE** last=list?field<BYTE**>(list,444):nullptr;
                DWORD count=first && last>=first?(DWORD)(last-first):0;
                fprintf(logFile,"MAIL page number=%lu offset=%lu total=%lu visible=%lu ids=",field<DWORD>(mail,120),field<DWORD>(mail,104),field<DWORD>(mail,108),count);
                for(DWORD i=0;i<count;++i)fprintf(logFile,"%lu,",field<DWORD>(first[i],4));
                fprintf(logFile,"\n");fflush(logFile);return 1;}
            if(wp==104){BYTE* first=field<BYTE*>(mail,68);BYTE* last=field<BYTE*>(mail,72);DWORD count=first && last>=first?(DWORD)(last-first)/156:0;
                fprintf(logFile,"MAIL inbox count=%lu\n",count);
                for(DWORD i=0;i<count;++i){BYTE* row=first+156*i;fprintf(logFile,"MAIL row id=%lu from=%lu to=%lu flags=%u title=%s sender=%s body=%s\n",field<DWORD>(row,140),field<DWORD>(row,92),field<DWORD>(row,124),field<WORD>(row,144),readText(row+36).c_str(),readText(row+96).c_str(),readText(row+64).c_str());}
                auto label=[](BYTE* control)->const wchar_t*{return control && field<const wchar_t*>(control,124)?field<const wchar_t*>(control,124):L"";};
                fprintf(logFile,"MAIL detail sender=%ls subject=%ls\n",label(field<BYTE*>(mail,80)),label(field<BYTE*>(mail,84)));
                fflush(logFile);return 1;}
            auto value=[](BYTE* control)->const wchar_t*{return control && field<const wchar_t*>(control,124)?field<const wchar_t*>(control,124):L"";};
            BYTE* mailPanel=field<BYTE*>(mail,4);BYTE* write=field<BYTE*>(mail,20);BYTE* compare=field<BYTE*>(achievement,4);
            auto bits=readText(achievement+72);unsigned nonzero=0;for(unsigned char bit:bits)if(bit)++nonzero;
            fprintf(logFile,"MENU extra mailVisible=%d writeVisible=%d tab=%d recipient=%ls sendLabel=%ls achieveVisible=%d achieveName=%s target=%lu achieveBytes=%u achieveNonzero=%u\n",
                mailPanel?(field<BYTE>(mailPanel,56)&1):0,write?(field<BYTE>(write,56)&1):0,field<BYTE*>(mail,12)?field<int>(field<BYTE*>(mail,12),132):-1,
                value(field<BYTE*>(mail,132)),value(field<BYTE*>(mail,128)),compare?(field<BYTE>(compare,56)&1):0,ansi(value(field<BYTE*>(achievement,16))).c_str(),field<DWORD>(app,3608),(unsigned)bits.size(),nonzero);fflush(logFile);return 1;
        } else if(wp==99) {
            BYTE* app=field<BYTE*>(va(0x53966c),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            BYTE* edit=field<BYTE*>(app,6104+1220);BYTE* button=field<BYTE*>(app,6104+1216);
            if(!edit || !button || !set || !click)return 0;
            set(edit,L"Native room whisper QA",false);click(button);return 1;
        } else if(wp==95) {
            BYTE request[40]={};field<WORD>(request,4)=0x709c;field<DWORD>(request,28)=localUserId;sendLocal(nullptr,nullptr,request);return 1;
        } else if(wp==93 || wp==94) {
            BYTE request[100]={};wchar_t body[512]=L"Native team QA message";
            GetEnvironmentVariableW(L"REBORN_PAGE_QA_CHAT_BODY",body,_countof(body));
            field<WORD>(request,4)=0x7075;field<DWORD>(request,28)=wp==94?4:(DWORD)lp;field<DWORD>(request,32)=wp==94?(DWORD)lp:0;
            field<wchar_t*>(request,68)=body;field<DWORD>(request,84)=(DWORD)wcslen(body);field<DWORD>(request,88)=_countof(body)-1;
            sendLocal(nullptr,nullptr,request);return 1;
        } else if(wp==90 || wp==91 || wp==92 || wp==96 || wp==97 || wp==98) {
            BYTE* app=field<BYTE*>(va(0x53966c),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            BYTE* context=app+3556;BYTE* menu=field<BYTE*>(context,4);
            if(wp==92){reborn::pvp::Room room={};bool present=roomSnapshot(room);fprintf(logFile,"ROOM native present=%d hasRoom=%d id=%lu seat=%lu guest=%lu started=%lu\n",present,hasRoom,sharedRoomId,sharedSeat,room.members[1].id,room.started);fprintf(logFile,"LOBBYQA identity=%lu recoveries=%lu\n",reborn::pvp::participantId(),sharedLobby.networkRecoveries());fflush(logFile);return present;}
            if(!menu)return 0;
            if(wp==97 || wp==98) {
                auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
                BYTE* m=manager?manager():nullptr;
                // Retail registration controls whether the menu is drawn. Keep
                // its native visibility flag; hiding it would poison the next
                // real CheckContextMenuMessage, which does not unhide controls.
                if(wp==98){if(m && field<BYTE*>(m,304)==menu)field<BYTE*>(m,304)=nullptr;
                    qaVirtualCursor=false;qaCapturedWindow=nullptr;qaRoomContextSource=nullptr;return 1;}
                auto selected=(void* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedData@CDXComboBox@RMDXF@@QAEPAXXZ");
                auto item=(BYTE* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@XZ");
                BYTE* recipient=field<BYTE*>(app,6104+1256);BYTE* channel=field<BYTE*>(app,6104+1252);
                BYTE* selectedChannel=channel && item?item(channel):nullptr;wchar_t whisper[128]={};LoadStringW((HMODULE)game,0xb1,whisper,_countof(whisper));
                const wchar_t* label=selectedChannel?field<const wchar_t*>(selectedChannel,0):nullptr;
                bool isWhisper=label && whisper[0] && wcscmp(label,whisper)==0;
                fprintf(logFile,"ROOM menu registered=%d visible=%d target=%lu recipient=%lu channel=%lu whisperSelected=%d x=%d y=%d\n",m && field<BYTE*>(m,304)==menu,(field<BYTE>(menu,56)&1)!=0,
                    field<BYTE*>(menu,88)?field<DWORD>(field<BYTE*>(menu,88),52):0,recipient && selected?(DWORD)selected(recipient):0,channel && selected?(DWORD)selected(channel):0,isWhisper,field<int>(menu,12),field<int>(menu,16));fflush(logFile);return 1;
            }
            if(wp==91) {
                if(lp<0 || lp>7)return 0;
                const int offsets[]={12,16,40,20,28,32,24,44};
                BYTE* button=field<BYTE*>(context,offsets[lp]);
                auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
                BYTE* parent=button?field<BYTE*>(button,64):nullptr;
                fprintf(logFile,"ROOM action=%ld button=%p parent=%p menu=%p source=%p\n",(long)lp,button,parent,menu,qaRoomContextSource);fflush(logFile);
                if(!parent || parent!=menu || !qaRoomContextSource)return 0;
                field<BYTE*>(menu,88)=qaRoomContextSource;
                qaVirtualCursor=false;
                if(button && click)click(button);return button && click?1:0;
            }
            BYTE* source=nullptr;
            for(int i=0;i<16;++i){BYTE* card=field<BYTE*>(app,1856+12+4*i);if(card && field<DWORD>(card,52)==(DWORD)lp){source=card;break;}}
            auto preflight=source?(bool (__stdcall*)(BYTE*,int,void*))field<void*>(source,100):nullptr;
            bool allowed=preflight && preflight(source,0,field<void*>(source,104));
            if(wp==96) {
                if(!allowed)return 0;
                RECT bounds=field<RECT>(source,28);POINT point={(bounds.left+bounds.right)/2,(bounds.top+bounds.bottom)/2};
                if(BYTE* owner=field<BYTE*>(source,96)){point.x+=field<int>(owner,12);point.y+=field<int>(owner,16);}
                auto contains=(bool (__thiscall*)(void*,const POINT&))(*(void***)source)[10];
                auto check=(bool (__thiscall*)(void*,UINT,const POINT&,UINT,LPARAM))GetProcAddress(gui,"?CheckContextMenuMessage@CDXControl@RMDXF@@QAE_NIABUtagPOINT@@IJ@Z");
                auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
                if(!contains || !check || !manager || !contains(source,point))return 0;
                qaVirtualPoint=point;ClientToScreen(window,&qaVirtualPoint);qaVirtualCursor=true;
                bool down=check(source,WM_RBUTTONDOWN,point,MK_RBUTTON,MAKELPARAM(point.x,point.y));
                bool up=check(source,WM_RBUTTONUP,point,0,MAKELPARAM(point.x,point.y));
                BYTE* m=manager();bool registered=field<BYTE*>(m,304)==menu && field<BYTE*>(menu,88)==source;
                if(registered)qaRoomContextSource=source;
                fprintf(logFile,"ROOM pointer target=%lu down=%d up=%d registered=%d visible=%d x=%ld y=%ld\n",(DWORD)lp,down,up,registered,(field<BYTE>(menu,56)&1)!=0,point.x,point.y);fflush(logFile);
                if(!registered)qaVirtualCursor=false;return registered?1:0;
            }
            fprintf(logFile,"ROOM context target=%lu source=%p allowed=%d\n",(DWORD)lp,source,allowed);fflush(logFile);
            if(!allowed)return 0;
            qaRoomContextSource=source;
            auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            auto panel=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetPanel@CDXControl@RMDXF@@QAEXPAVCDXPanel@2@@Z");
            auto location=(void (__thiscall*)(void*,int,int))GetProcAddress(gui,"?SetLocation@CDXControl@RMDXF@@QAEXHH@Z");
            if(!manager || !panel || !location)return 0;
            BYTE* m=manager();panel(menu,m+76);field<BYTE*>(menu,88)=source;location(menu,450,250);
            // Native menu registration tail, without right-button SetCapture or mouse positioning.
            field<BYTE*>(m,304)=menu;field<BYTE*>(menu,64)=m+76;
            if(field<BYTE*>(menu,92))panel(field<BYTE*>(menu,92),m+76);
            auto visible=(void (__thiscall*)(void*,bool))GetProcAddress(gui,"?SetVisible@CDXControl@RMDXF@@QAEX_N@Z");
            if(visible)visible(menu,true);
            return 1;
        } else if(wp==160){
            BYTE* app=field<BYTE*>(va(0x53966c),0);BYTE* detail=app?field<BYTE*>(app,lp?9212:9036):nullptr;
            fprintf(logFile,"PROFILEQA snapshot kind=%ld present=%u",(long)lp,detail?1u:0u);
            if(detail){fprintf(logFile," id=%lu level=%lu avatar=%lu online=%u gold=%lu seconds=%lu streak=%lu bits=",field<DWORD>(detail,32),field<DWORD>(detail,188),field<DWORD>(detail,68),field<BYTE>(detail,72),field<DWORD>(detail,184),field<DWORD>(detail,228),field<DWORD>(detail,176));
                const auto bits=readText(detail+108);for(unsigned char b:bits)fprintf(logFile,"%02x",b);
                for(int offset:{140,156}){BYTE* first=field<BYTE*>(detail,offset+4);BYTE* end=field<BYTE*>(detail,offset+8);
                    fprintf(logFile," %s=",offset==140?"modes":"weapons");
                    for(BYTE* p=first;p && p<end;p+=32)fprintf(logFile,"%lu:%lu:%lu:%lu:%lu;",field<DWORD>(p,4),field<DWORD>(p,offset==140?12:8),field<DWORD>(p,offset==140?16:12),field<DWORD>(p,20),field<DWORD>(p,offset==140?24:28));}}
            const auto compare=app?readText(app+5304):std::string();fprintf(logFile," comparison=");for(unsigned char b:compare)fprintf(logFile,"%02x",b);
            BYTE* own=field<BYTE*>(va(0x539670),0);fprintf(logFile," ownSeconds=%lu ownHours=",own?field<DWORD>(own,184):0);
            BYTE* hours=app?field<BYTE*>(app,9184):nullptr;WORD* first=hours?field<WORD*>(hours,152):nullptr;WORD* end=hours?field<WORD*>(hours,156):nullptr;
            for(WORD* p=first;p && p<end;++p)fprintf(logFile,"%u,",(unsigned)*p);
            fprintf(logFile," cardActive=%u compareActive=%u achievementActive=%u stars=%lu\n",app && qaPopupActive(field<BYTE*>(app,8948))?1u:0u,app && qaPopupActive(field<BYTE*>(app,9060))?1u:0u,app && qaPopupActive(field<BYTE*>(app,5236))?1u:0u,detail?field<DWORD>(detail,136):0);fflush(logFile);return detail?1:0;
        } else if(wp==163){
            BYTE* list=qaPageControl(L"MyFriend",L"ALLFriend");HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto choose=(void (__thiscall*)(void*,int))GetProcAddress(gui,"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            BYTE* button=qaPageControl(L"FriendContextMenu",L"AchieveCompare");
            if(!list || !button || lp<0)return 0;
            int index=(int)lp;if(lp>16){index=-1;BYTE** first=field<BYTE**>(list,440);BYTE** end=field<BYTE**>(list,444);for(BYTE** p=first;p && p<end;++p)if(field<DWORD>(*p,4)==(DWORD)lp){index=(int)(p-first);break;}}
            if(index<0)return 0;choose(list,index);click(button);return 1;
        } else if(wp==164){
            BYTE* app=field<BYTE*>(va(0x53966c),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");if(!app)return 0;
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            auto label=[](BYTE* control)->std::string{return control && field<const wchar_t*>(control,124)?ansi(field<const wchar_t*>(control,124)):std::string();};
            auto texture=[](BYTE* control)->int{BYTE** first=control?field<BYTE**>(control,72):nullptr;BYTE** end=control?field<BYTE**>(control,76):nullptr;return first && end>first?field<int>(*first,48):-1;};
            fprintf(logFile,"PROFILEQA achievements active=%u page=%lu pages=%lu ownName=%s targetName=%s ownStars=%s targetStars=%s rows=",qaPopupActive(field<BYTE*>(app,5236))?1u:0u,field<DWORD>(app,5300),field<DWORD>(app,5296),label(field<BYTE*>(app,5244)).c_str(),label(field<BYTE*>(app,5248)).c_str(),label(field<BYTE*>(app,5284)).c_str(),label(field<BYTE*>(app,5288)).c_str());
            for(int i=0;i<8;++i){BYTE* line=field<BYTE*>(app,5252+4*i);if(!line || !(field<BYTE>(line,56)&1))continue;BYTE* panel=field<BYTE*>(line,92);if(panel && get)fprintf(logFile,"%d:%d:%d;",i,texture(get(panel,2)),texture(get(panel,3)));}
            fprintf(logFile,"\n");fflush(logFile);return 1;
        } else if(wp==165){
            BYTE* app=field<BYTE*>(va(0x53966c),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto emit=(void (__thiscall*)(void*,UINT,bool,void*))GetProcAddress(gui,"?SendEvent@CDXPanel@RMDXF@@QAEXI_NPAVCDXControl@2@@Z");
            BYTE* spin=app?field<BYTE*>(app,5292):nullptr;if(!spin || !emit)return 0;emit(field<BYTE*>(spin,64),lp?2818:2817,true,spin);return 1;
        } else if(wp==161 || wp==162){
            BYTE request[40]={};field<WORD>(request,4)=wp==161?0x2021:0x2024;field<DWORD>(request,28)=(DWORD)lp;sendLocal(nullptr,nullptr,request);return 1;
        } else if(wp==88 || wp==89) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");BYTE* app=field<BYTE*>(va(0x53966c),0);
            if(wp==88) {
                if(lp<0 || lp>4)return 0;BYTE* title=field<BYTE*>(app,8224+24+4*lp);
                auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");if(title)click(title);return title?1:0;
            }
            BYTE* spin=field<BYTE*>(app,8224+84);if(!spin || lp<0 || lp>1)return 0;
            auto emit=(void (__thiscall*)(void*,UINT,bool,void*))GetProcAddress(gui,"?SendEvent@CDXPanel@RMDXF@@QAEXI_NPAVCDXControl@2@@Z");
            emit(field<BYTE*>(spin,64),lp?2818:2817,true,spin);return 1;
        } else if(wp>=84 && wp<=87) {
            BYTE* app=field<BYTE*>(va(0x53966c),0);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            if(wp==84) {
                BYTE* list=qaPageControl(L"MyFriend",L"ALLFriend");if(!list)return 0;
                auto choose=(void (__thiscall*)(void*,int))GetProcAddress(gui,"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");
                int index=(int)lp;if(lp>16){index=-1;BYTE** first=field<BYTE**>(list,440);BYTE** end=field<BYTE**>(list,444);for(BYTE** p=first;p && p<end;++p)if(field<DWORD>(*p,4)==(DWORD)lp){index=(int)(p-first);break;}}
                if(index<0)return 0;choose(list,index);
                auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
                BYTE* button=field<BYTE*>(app,7884);if(button)click(button);return button?1:0;
            }
            if(wp==85) {
                BYTE* detail=field<BYTE*>(app,lp?9212:9036);
                if(detail){BYTE* mode=field<BYTE*>(detail,144);BYTE* weapon=field<BYTE*>(detail,160);NativeAccountRecord target;std::string equipment;
                    if(specialFindAccount(field<DWORD>(detail,32),{},target))equipment=detailEquipment(target);
                    fprintf(logFile,"DETAIL native id=%lu level=%lu avatar=%lu team=%lu name=%s equipment=%s seconds=%lu kills=%lu deaths=%lu shots=%lu hits=%lu equipmentSource=account-store\n",field<DWORD>(detail,32),field<DWORD>(detail,188),field<DWORD>(detail,68),field<DWORD>(detail,224),readText(detail+36).c_str(),equipment.c_str(),field<DWORD>(detail,228),mode?field<DWORD>(mode,20):0,mode?field<DWORD>(mode,24):0,weapon?field<DWORD>(weapon,8):0,weapon?field<DWORD>(weapon,12):0);
                }
                else fprintf(logFile,"DETAIL native missing\n");fflush(logFile);return detail?1:0;
            }
            if(wp==87) {
                auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
                BYTE* button=field<BYTE*>(app,9028);if(button)click(button);return button?1:0;
            }
            auto close=(void (__thiscall*)(void*,UINT,bool,bool))GetProcAddress(gui,"?Return@CDXPopupPanel@RMDXF@@QAEXK_N0@Z");
            BYTE* panel=field<BYTE*>(app,lp?9060:8948);if(panel && close)close(panel,2,true,false);return panel && close?1:0;
        } else if(wp==80){
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");BYTE* tab=qaPageControl(lp==1?L"Honour":L"FriendAndTeam",lp==1?L"MainTab":L"Tab");if(!tab)return 0;
            if(!qaPopupActive(field<BYTE*>(tab,64)))return 1;
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            BYTE* button=get(field<BYTE*>(tab,64),lp==1?5:6);
            return qaPressNativeButton(button)?1:0;
        } else if(wp==81 || wp==82 || wp==83) {
            if(wp==83){BYTE request[40]={};field<WORD>(request,4)=0x2064;sendLocal(nullptr,nullptr,request);return 1;}
            BYTE request[140]={};field<WORD>(request,4)=wp==81?0x2065:0x2061;
            if(wp==81){
                char qaRoomName[128]="NativeIconRoom",mask[16]={};
                GetEnvironmentVariableA("REBORN_PAGE_QA_ROOM_NAME",qaRoomName,sizeof(qaRoomName));
                DWORD slots=3;if(GetEnvironmentVariableA("REBORN_PAGE_QA_ROOM_MASK",mask,sizeof(mask))){unsigned value=0;if(sscanf_s(mask,"%u",&value)==1 && (value&1) && !(value&~reborn::pvpSeatMask))slots=value;}
                field<DWORD>(request,32)=slots;text(request+36,qaRoomName);text(request+64,"");text(request+92,"RoomMode=FreeMode|GameMode=0|GameScene=4|OverCondition=0|ModeType=0");}
            else field<DWORD>(request,28)=(DWORD)lp;
            sendLocal(nullptr,nullptr,request);fprintf(logFile,"ICON room id=%lu seat=%lu team=%lu\n",sharedRoomId,sharedSeat,specialState.team);fflush(logFile);return 1;
        } else if(wp>=74 && wp<=79) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            auto select=(void (__thiscall*)(void*,int,bool))GetProcAddress(gui,"?SetLastClickedIndex@CDXTabIcon@RMDXF@@QAEXH_N@Z");
            if(wp==74){
                BYTE* tab=qaPageControl(L"Honour",L"MainTab");if(!tab)return 0;
                auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
                auto pop=(DWORD (__thiscall*)(void*,void*,bool,void*))GetProcAddress(gui,"?PopPanel@CDXGUIManager@RMDXF@@QAEKPAVCDXPopupPanel@2@_NPAX@Z");
                pop(manager(),field<BYTE*>(tab,64),true,nullptr);return 1;
            }
            if(wp==75){
                if(lp==1){BYTE* tab=qaPageControl(L"Honour",L"MainTab");if(tab)select(tab,1,true);}
                else {BYTE* app=field<BYTE*>(va(0x53966c),0);BYTE* ranks=app+8224;BYTE* first=field<BYTE*>(ranks,108);BYTE* last=field<BYTE*>(ranks,112);
                    fprintf(logFile,"RANK native offset=%lu total=%lu kind=%lu rows=%u\n",first && last>first?field<DWORD>(first,60)-1:0,field<DWORD>(ranks,96),field<DWORD>(ranks,100),first && last>=first?(unsigned)(last-first)/64:0);
                    for(BYTE* row=first;row && row<last;row+=64)fprintf(logFile,"RANK row id=%lu position=%lu name=%s points=%lu wins=%lu losses=%lu members=%lu\n",field<DWORD>(row,4),field<DWORD>(row,60),readText(row+16).c_str(),field<DWORD>(row,56),field<DWORD>(row,44),field<DWORD>(row,48),field<DWORD>(row,52));fflush(logFile);
                }return 1;
            }
            if(wp==76){const wchar_t* names[]={L"First",L"Last",L"MyPlace"};if(lp<0 || lp>2)return 0;BYTE* button=qaPageControl(L"Team",names[lp]);if(button)click(button);return button?1:0;}
            if(wp==77){BYTE* button=qaPageControl(L"Roomyk",L"MyInfoBtn");if(button)click(button);return button?1:0;}
            if(wp==78){BYTE* tab=qaPageControl(L"FriendAndTeam",L"Tab");if(tab)select(tab,(int)lp,true);return tab?1:0;}
            if(wp==79){
                bool blocked=lp>=10;int action=(int)lp%10;
                BYTE* list=qaPageControl(blocked?L"Blacklist":L"MyFriend",blocked?L"ALLBlacklist":L"ALLFriend");if(!list)return 0;
                auto choose=(void (__thiscall*)(void*,int))GetProcAddress(gui,"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");choose(list,0);
                const wchar_t* name=blocked?L"DelBlacklist":action==0?L"DelFriend":L"AddtoBlack";
                BYTE* button=qaPageControl(blocked?L"Blacklist":L"MyFriend",name);if(button)click(button);return button?1:0;
            }
            return 0;
        } else if(wp==73) {
            fprintf(logFile,"ICON backbuffer captured=%d\n",qaPageCapture());fflush(logFile);return 1;
        } else if(wp==72) {
            auto native=(DWORD (__cdecl*)(const char*,bool))GetProcAddress(GetModuleHandleW(L"RMCommon.dll"),"?GetStringID@CPackageArchive@RMDXF@@SAKPBD_N@Z");
            bool passed=native!=nullptr;DWORD random=0x81234876u;
            for(int sample=0;passed && sample<512;++sample) {
                std::string bytes(100,'\0');for(char& ch:bytes){random=random*1664525u+1013904223u;ch=(char)(random>>24);}
                if(sample<100)bytes[sample]='\0';
                passed=specialIconHash(bytes)==native(bytes.c_str(),true);
            }
            fprintf(logFile,"ICON hash nativeParity=%d samples=512\n",passed);fflush(logFile);return passed?1:0;
        } else if(wp==70) {
            wchar_t enabled[2];bool allowed=GetEnvironmentVariableW(L"REBORN_PAGE_QA_PVE_RESULT",enabled,2) || GetEnvironmentVariableW(L"REBORN_PAGE_QA_NATURAL_PVE",enabled,2);
            if(!characterCreated || !allowed || lp<0 || lp>1)return 0;
            if(InterlockedCompareExchange(&matchRunning,1,0))return 0;
            roomOptions="RoomMode=FreeMode|GameMode=6|Difficulty=0|GameScene="+std::to_string(lp);
            HANDLE thread=CreateThread(nullptr,0,runMatch,nullptr,0,nullptr);
            if(thread)CloseHandle(thread);else InterlockedExchange(&matchRunning,0);return thread?1:0;
        } else if(wp==71) {
            std::lock_guard<std::mutex> lock(accountMutex);BYTE* profile=field<BYTE*>(va(0x539670),0);
            fprintf(logFile,"REWARD account xp=%lu gold=%lu profileXP=%lu profileGold=%lu running=%ld session=%ls\n",accountExperience,accountGold,field<DWORD>(profile,200),field<DWORD>(profile,204),matchRunning,lastSettlement.c_str());fflush(logFile);return 1;
        } else if(wp==68 || wp==69) {
            BYTE* tab=qaPageControl(L"FriendAndTeam",L"Tab");if(!tab)return 0;
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            if(wp==68){
                auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
                auto pop=(DWORD (__thiscall*)(void*,void*,bool,void*))GetProcAddress(gui,"?PopPanel@CDXGUIManager@RMDXF@@QAEKPAVCDXPopupPanel@2@_NPAX@Z");
                pop(manager(),field<BYTE*>(tab,64),true,nullptr);
            } else {
                auto select=(void (__thiscall*)(void*,int,bool))GetProcAddress(gui,"?SetLastClickedIndex@CDXTabIcon@RMDXF@@QAEXH_N@Z");
                select(tab,3,true);
            }
            return 1;
        } else if(wp>=60 && wp<=67) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");BYTE* radio=qaPageControl(L"UploadIconUI",L"select1");BYTE* panel=radio?field<BYTE*>(radio,64):nullptr;
            if(wp==60){
                if(!panel)return 0;
                auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
                auto pop=(DWORD (__thiscall*)(void*,void*,bool,void*))GetProcAddress(gui,"?PopPanel@CDXGUIManager@RMDXF@@QAEKPAVCDXPopupPanel@2@_NPAX@Z");
                fprintf(logFile,"ICON popup opened\n");fflush(logFile);pop(manager(),panel,true,nullptr);return 1;
            }
            if(wp==63){BYTE* profile=field<BYTE*>(va(0x539670),0);fprintf(logFile,"ICON native hash=%lu persisted=%lu bytes=%u count=%lu selected=%ls\n",field<DWORD>(profile,256),specialState.iconHash,(unsigned)specialState.teamIcon.size(),itemCounts[414012],field<const wchar_t*>(field<BYTE*>(va(0x53966c),0),10100));fflush(logFile);return 1;}
            if(wp==67){BYTE* app=field<BYTE*>(va(0x53966c),0);fprintf(logFile,"ICON pages=%lu page=%lu\n",field<DWORD>(app,10076),field<DWORD>(app,10080));fflush(logFile);return 1;}
            if(!panel)return 0;
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            if(wp==62 || wp==64 || wp==65 || wp==66){
                BYTE* button=get(panel,wp==62?1:wp==64?9:wp==65?8:2);
                auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");
                auto key=(bool (__thiscall*)(void*,UINT,UINT,LPARAM))GetProcAddress(gui,"?HandleKey@CDXButton@RMDXF@@UAE_NIIJ@Z");
                focus(panel,button);key(button,WM_KEYDOWN,VK_RETURN,1);key(button,WM_KEYUP,VK_RETURN,0xc0000001);return 1;
            }
            wchar_t wanted[128]={};GetEnvironmentVariableW(L"REBORN_ICON_QA_FILE",wanted,128);
            for(int i=3;i<=7;++i){BYTE* item=get(panel,i);const wchar_t* file=item?field<const wchar_t*>(item,52):nullptr;
                if(!item || !(field<BYTE>(item,56)&1) || !file)continue;
                fprintf(logFile,"ICON candidate=%ls\n",file);fflush(logFile);
                if(_wcsicmp(file,wanted))continue;
                auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");
                auto key=(bool (__thiscall*)(void*,UINT,UINT,LPARAM))GetProcAddress(gui,"?HandleKey@CDXRadioButton@RMDXF@@UAE_NIIJ@Z");
                focus(panel,item);key(item,WM_KEYDOWN,VK_SPACE,0);key(item,WM_KEYUP,VK_SPACE,0);return 1;
            }return 0;
        } else if(wp==59) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");auto manager=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            BYTE* m=manager();BYTE* first=field<BYTE*>(m,524);BYTE* end=field<BYTE*>(m,528);
            if(first && end>first){BYTE* popup=field<BYTE*>(end-4,0);if(popup && field<DWORD>(popup,8)==21){
                auto finish=(void (__thiscall*)(void*,UINT,bool))GetProcAddress(gui,"?Return@CDXMessageBox@RMDXF@@QAEXI_N@Z");
                finish(popup,(UINT)lp,true);fprintf(logFile,"GOV messagebox button=%u\n",(unsigned)lp);fflush(logFile);return 1;
            }}return 0;
        } else if(wp>=50 && wp<=55) {
            if(wp<=52) {
                BYTE request[64]={};field<WORD>(request,4)=0x709e;field<DWORD>(request,28)=(DWORD)lp;field<DWORD>(request,32)=wp==50?1:wp==51?0:2;field<DWORD>(request,36)=localUserId;
                sendLocal(nullptr,nullptr,request);
            } else if(wp==54) {
                std::lock_guard<std::mutex> lock(accountMutex);++accountGold;bool saved=saveAccount();
                fprintf(logFile,"GOV personal saved=%d gold=%lu leader=%lu\n",saved,accountGold,specialState.teamOwner);fflush(logFile);
            } else if(wp==55) {
                BYTE request[80]={};field<WORD>(request,4)=0x70a8;text(request+28,"Native successor announcement");sendLocal(nullptr,nullptr,request);
            } else {
                BYTE* profile=field<BYTE*>(va(0x539670),0);BYTE* row=profile+244;
                auto count=[](BYTE* value)->unsigned {BYTE* first=field<BYTE*>(value,4);BYTE* last=field<BYTE*>(value,8);return first && last>=first?(unsigned)(last-first)/68:0;};
                fprintf(logFile,"GOV native team=%lu leader=%lu officers=%u members=%u persistedLeader=%lu revision=%lu message=%s\n",field<DWORD>(row,4),field<DWORD>(row+92,4),count(row+160),count(row+176),specialState.teamOwner,specialState.teamRevision,readText(row+64).c_str());fflush(logFile);
            }
            return 1;
        } else if(wp==142) {
            BYTE* box=qaPageControl(L"MyFriend",L"OnlyOnline");
            auto toggle=(void (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?OnHotKey@CDXCheckBox@RMDXF@@UAEXXZ");
            if(box && toggle)toggle(box);
            fprintf(logFile,"SOCIAL offlineCheckbox invoked=%u\n",box && toggle?1u:0u);fflush(logFile);return box && toggle?1:0;
        } else if(wp==140) {
            BYTE request[64]={};field<WORD>(request,4)=0x70b4;field<DWORD>(request,28)=(DWORD)lp;field<DWORD>(request,32)=2;sendLocal(nullptr,nullptr,request);return 1;
        } else if(wp==141) {
            static std::wstring savedPath;
            if(lp && savedPath.empty()){savedPath=accountFile;accountFile=root+std::wstring(L"\\missing-friends-qa\\account.ini");}
            else if(!lp && !savedPath.empty()){accountFile=savedPath;savedPath.clear();}
            fprintf(logFile,"SOCIAL qaSaveFailure active=%u\n",savedPath.empty()?0u:1u);fflush(logFile);return 1;
        } else if(wp>=40 && wp<=47) {
            if(wp!=40) {
                const WORD codes[]={0x7044,0x7047,0x7048,0x70b4,0x70b2,0x7046};
                if(wp<=46){BYTE request[64]={};field<WORD>(request,4)=codes[wp-41];field<DWORD>(request,28)=(DWORD)lp;field<DWORD>(request,32)=1;sendLocal(nullptr,nullptr,request);}
            } else specialBuddyList();
            if(wp==47) {
                BYTE* profile=field<BYTE*>(va(0x539670),0);
                for(int offset:{484,496}) {
                    BYTE* head=field<BYTE*>(profile,offset+4);std::vector<BYTE*> pending;
                    if(head)pending.push_back(field<BYTE*>(head,4));unsigned visited=0;
                    while(!pending.empty() && visited++<1024){BYTE* node=pending.back();pending.pop_back();if(!node || node==head || field<BYTE>(node,85))continue;
                        BYTE* row=node+16;fprintf(logFile,"SOCIAL native map=%s id=%lu online=%u relation=%lu name=%s level=%lu avatar=%lu\n",offset==484?"friends":"blacklist",field<DWORD>(row,4),field<BYTE>(row,44),field<DWORD>(row,64),readText(row+8).c_str(),field<DWORD>(row,52),field<DWORD>(row,40));
                        pending.push_back(field<BYTE*>(node,0));pending.push_back(field<BYTE*>(node,8));
                    }
                    fprintf(logFile,"SOCIAL count map=%s size=%lu\n",offset==484?"friends":"blacklist",field<DWORD>(profile,offset+8));
                }
                fprintf(logFile,"SOCIAL snapshot complete\n");fflush(logFile);
            }
            return 1;
        } else if(wp==33) {
            BYTE request[80]={};field<DWORD>(request,28)=1;field<WORD>(request,4)=0x2017;sendLocal(nullptr,nullptr,request);field<WORD>(request,4)=0x2031;sendLocal(nullptr,nullptr,request);return 1;
        } else if(wp==30 || wp==32) {
            BYTE* edit=qaPageControl(L"AddTeammate",L"NickName");fprintf(logFile,"PAGE invite edit=%p\n",edit);fflush(logFile);if(!edit)return 0;
            BYTE* popup=field<BYTE*>(edit,64);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            auto pop=(DWORD (__thiscall*)(void*,void*,bool,void*))GetProcAddress(gui,"?PopPanel@CDXGUIManager@RMDXF@@QAEKPAVCDXPopupPanel@2@_NPAX@Z");
            auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            if(wp==30){fprintf(logFile,"PAGE invite popup=%p id=%lu resultHandler=%p\n",popup,field<DWORD>(popup,4),field<void*>(popup,240));fflush(logFile);DWORD result=pop(manager(),popup,true,nullptr);fprintf(logFile,"PAGE invite popup returned=%lu\n",result);fflush(logFile);return 1;}
            wchar_t target[64]={};GetEnvironmentVariableW(L"REBORN_SPECIAL_RECIPIENT",target,64);set(edit,target,false);BYTE* button=get(popup,1);
            auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");
            auto key=(bool (__thiscall*)(void*,UINT,UINT,LPARAM))GetProcAddress(gui,"?HandleKey@CDXButton@RMDXF@@UAE_NIIJ@Z");
            focus(popup,button);key(button,WM_KEYDOWN,VK_RETURN,1);key(button,WM_KEYUP,VK_RETURN,0xc0000001);return 1;
        } else if(wp==31) {
            BYTE* profile=field<BYTE*>(va(0x539670),0);
            fprintf(logFile,"PAGE team persisted=%lu native=%lu owner=%lu token=%lu\n",specialState.team,profile?field<DWORD>(profile,176):0,specialState.teamOwner,specialState.teamToken);fflush(logFile);return 1;
        } else if(wp==1) {
            alignas(4) BYTE request[160]={};field<WORD>(request,4)=0x7017;field<DWORD>(request,28)=1;sendLocal(nullptr,nullptr,request);
        } else if(wp>=2 && wp<=4) {
            BYTE* tab=qaPageControl(wp==2?L"Roomyk":wp==3?L"Shop":L"PlayerManage",wp==2?L"MainTab":wp==3?L"ShopTab":L"PMTab");
            fprintf(logFile,"PAGE tab control=%p\n",tab);fflush(logFile);
            if(!tab)return -1;
            auto select=(void (__thiscall*)(void*,int,bool))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?SetLastClickedIndex@CDXTabIcon@RMDXF@@QAEXH_N@Z");
            select(tab,(int)lp,true);
        } else if(wp==10) {
            const wchar_t* groups[]={L"SRaiment",L"SArms",L"PRaiment",L"PArms"};
            const wchar_t* names[]={L"SRaimentTab",L"SArmsTab",L"PRaimentTab",L"PArmsTab"};
            int group=(int)lp/100,index=(int)lp%100;if(group<0 || group>=4)return -1;
            BYTE* tab=qaPageControl(groups[group],names[group]);if(!tab)return -1;
            auto select=(void (__thiscall*)(void*,int,bool))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?SetLastClickedIndex@CDXTabIcon@RMDXF@@QAEXH_N@Z");select(tab,index,true);
        } else if(wp==20 || wp==21 || wp==27) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            auto bind=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetOverControl@CDXControl@RMDXF@@QAEXPAV12@@Z");
            auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            BYTE* pane=qaPageControl(wp==20?L"Shop":L"PlayerManage",wp==27?L"Enhance":L"Other");
            DWORD target=(DWORD)(lp<0?-lp:lp);bool found=false;
            for(int i=2;pane && i<=(wp==20?5:10);++i) {
                BYTE* radio=get(pane,i);BYTE* row=radio?field<BYTE*>(radio,52):nullptr;
                if(!row || !(field<BYTE>(radio,56)&1))continue;
                DWORD id=field<DWORD>(row,wp==20?16:wp==27?8:12);
                fprintf(logFile,"PAGE special grid=%u id=%lu wanted=%lu\n",(unsigned)wp,id,target);fflush(logFile);
                if(id!=target)continue;
                focus(pane,radio);BYTE* over=field<BYTE*>(radio,92);bind(radio,over);
                BYTE* button=get(over,wp==20?(lp<0?7:6):wp==27?7:9);if(!button)return -2;
                fprintf(logFile,"PAGE special click item=%lu parent=%lu button=%lu visible=%u\n",id,field<DWORD>(over,4),field<DWORD>(button,4),field<BYTE>(button,56)&1);fflush(logFile);
                click(button);found=true;break;
            }
            return found?1:0;
        } else if(wp==22) {
            wchar_t name[64]={};GetEnvironmentVariableW(L"REBORN_SPECIAL_RECIPIENT",name,64);
            BYTE* app=field<BYTE*>(va(0x53966c),0);field<BYTE>(app,3688)=1;
            auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            set(field<void*>(app,3672),name,false);
            BYTE* child=qaPageControl(L"PresentPop",L"Arms");BYTE* popup=child?field<BYTE*>(child,64):nullptr;
            auto click=(void (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            if(popup)click(get(popup,1));return popup?1:0;
        } else if(wp==23) {
            std::lock_guard<std::mutex> lock(accountMutex);specialMailList();return 1;
        } else if(wp==24) {
            BYTE* control=qaPageControl(L"PresentBox",L"item1");
            auto click=(void (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            if(control && field<BYTE>(control,56)&1)click(control);return 1;
        } else if(wp==25) {
            BYTE* control=qaPageControl(L"Roomyk",L"MyPresentBtn");
            auto click=(void (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");if(control)click(control);return control?1:0;
        } else if(wp==26) {
            BYTE* edit=qaPageControl(L"CreateTeam",L"TeamName");if(!edit)return 0;
            wchar_t name[64]={};if(!GetEnvironmentVariableW(L"REBORN_PAGE_QA_TEAM_NAME",name,64))GetEnvironmentVariableW(L"REBORN_SPECIAL_RECIPIENT",name,64);
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");auto set=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");set(edit,name,false);
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");return qaPressNativeButton(get(field<void*>(edit,64),2))?1:0;
        } else if(wp==28) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");BYTE* list=qaPageControl(L"Enhance",L"EnhanceList");if(!list)return 0;
            auto select=(void (__thiscall*)(void*,int))GetProcAddress(gui,"?SelectItem@CDXMultiListBox@RMDXF@@QAEXH@Z");select(list,(int)lp);
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");click(get(field<void*>(list,64),1));return 1;
        } else if(wp==18) {
            BYTE* app=field<BYTE*>(va(0x53966c),0);BYTE* pane=field<BYTE*>(app,5572);
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            auto emit=(void (__thiscall*)(void*,unsigned,bool,void*))GetProcAddress(gui,"?SendEvent@CDXPanel@RMDXF@@QAEXI_NPAVCDXControl@2@@Z");
            for(int i=2;i<=10;++i){BYTE* radio=get(pane,i);BYTE* row=radio?field<BYTE*>(radio,52):nullptr;if(!radio || !(field<BYTE>(radio,56)&1) || !row)continue;
                DWORD id=field<DWORD>(row,12);fprintf(logFile,"PAGE owned id=%lu durability=%lu\n",id,field<DWORD>(row,8));
                if(id==(DWORD)lp && emit)emit(field<BYTE*>(pane,64),769,true,radio);
            }
            fflush(logFile);
        } else if(wp==17) {
            BYTE* app=field<BYTE*>(va(0x53966c),0);
            for(DWORD id:{210189903u,210201300u,210199904u}) {
                BYTE* row=((BYTE* (__thiscall*)(void*,DWORD*))va(0x4b1da0))(app+2848,&id);
                fprintf(logFile,"PAGE offer id=%lu flags=%lu max=%lu\n",id,field<DWORD>(row,8),field<DWORD>(row,44));
            }
            for(int i=1;i<=4;++i){wchar_t name[16];swprintf_s(name,L"item%d",i);BYTE* radio=qaPageControl(L"SArms",name);BYTE* row=radio?field<BYTE*>(radio,52):nullptr;fprintf(logFile,"PAGE grid row=%d visible=%d item=%lu flags=%lu\n",i,radio?(field<BYTE>(radio,56)&1):0,row?field<DWORD>(row,4):0,row?field<DWORD>(row,8):0);}
            fflush(logFile);
        } else if(wp==16) {
            BYTE* radio=qaPageControl(L"channel",L"Radio1");if(!radio)return 0;
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");
            auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");focus(field<void*>(radio,64),radio);
            auto key=(bool (__thiscall*)(void*,UINT,UINT,LPARAM))GetProcAddress(gui,"?HandleKey@CDXRadioButton@RMDXF@@UAE_NIIJ@Z");key(radio,WM_KEYDOWN,VK_SPACE,0);key(radio,WM_KEYUP,VK_SPACE,0);
            click(get(field<BYTE*>(radio,64),1));
        } else if(wp==14) {
            BYTE* pane=qaPageControl(L"PurchasePop",L"Raiment");BYTE* popup=pane?field<BYTE*>(pane,64):nullptr;
            if(!popup)return 0;
            fprintf(logFile,"PAGE popup=%p visible=%d open=%p confirm=%p opener=%p\n",popup,field<BYTE>(popup,56)&1,field<void*>(popup,196),field<void*>(popup,240),field<void*>(popup,88));fflush(logFile);
        } else if(wp==12 || wp==13) {
            HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
            auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
            BYTE* panel=qaPageControl(wp==12?(lp?L"SArms":L"SRaiment"):L"PurchasePop",wp==12?L"item1":L"Raiment");
            if(!panel)return -1;
            if(wp==13)panel=field<BYTE*>(panel,64);
            else {
                if(!(field<BYTE>(panel,56)&1) || !field<void*>(panel,52))return -1;
                auto focus=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?RequestFocus@CDXPanel@RMDXF@@QAEXPAVCDXControl@2@@Z");
                focus(field<BYTE*>(panel,64),panel);
                BYTE* over=field<BYTE*>(panel,92);
                auto bind=(void (__thiscall*)(void*,void*))GetProcAddress(gui,"?SetOverControl@CDXControl@RMDXF@@QAEXPAV12@@Z");
                bind(panel,over);panel=over; // Same ownership update as native mouse hover.
            }
            if(!panel)return -1;
            BYTE* button=get(panel,wp==12?6:1);
            auto click=(void (__thiscall*)(void*))GetProcAddress(gui,"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");click(button);
        } else if(wp==5 || wp==6) {
            BYTE* control=qaPageControl(wp==5?L"Shop":L"PlayerManage",lp?L"NextPage":L"PrePage");
            if(!control)return -1;
            auto click=(void (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?OnHotKey@CDXButton@RMDXF@@UAEXXZ");click(control);
        }
        BYTE* app=field<BYTE*>(va(0x53966c),0);
        fprintf(logFile,"PAGE done command=%u value=%ld catalog=%lu,%lu,%lu owned=%lu,%lu,%lu\n",(unsigned)wp,(long)lp,
            field<DWORD>(app,2856),field<DWORD>(app,2868),field<DWORD>(app,2880),field<DWORD>(app,5476),field<DWORD>(app,5500),field<DWORD>(app,5524));fflush(logFile);
        return 1;
    }
    return CallWindowProcW(qaPageOriginal,window,message,wp,lp);
}
static __declspec(noinline) LRESULT qaAchievementConfirm() {
    BYTE marker=0;auto tib=(NT_TIB*)NtCurrentTeb();
    fprintf(logFile,"PAGE begin command=115 value=0\nACHQA confirm stackUsed=%lu\n",
        (DWORD)((BYTE*)tib->StackBase-&marker));fflush(logFile);
    BYTE* popup=qaAchievementPopup();bool pressed=true;
    if(!qaPopupActive(popup))fprintf(logFile,"ACHQA popup already closed\n");
    else {
        auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),
            "?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
        pressed=qaPressNativeButton(get?get(popup,1):nullptr);
        fprintf(logFile,"ACHQA dismissed popup nativeKey=%d\n",pressed?1:0);
    }
    fprintf(logFile,"PAGE complete command=115 value=0\n");fflush(logFile);return pressed?1:0;
}
static LRESULT CALLBACK qaPageProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    // Retail modal loops reenter this window. Keep normal messages and popup
    // confirmation outside the large fixture dispatcher stack frame.
    if(message==WM_APP+0x3c0 && wp==115)return qaAchievementConfirm();
    if(message==WM_APP+0x3c0 || message==0x7075 || message==0x7076)
        return qaPageDispatch(window,message,wp,lp);
    return CallWindowProcW(qaPageOriginal,window,message,wp,lp);
}
static void qaPageBind(HWND window) {
    char token[64];if(!GetEnvironmentVariableA("REBORN_PAGE_QA_TOKEN",token,sizeof(token)) || qaPageWindow)return;
    qaPageOriginal=(WNDPROC)GetWindowLongPtrW(window,GWLP_WNDPROC);
    if(SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)qaPageProc)){qaPageWindow=window;SetWindowTextW(window,L"Patrix Reborn [临时商城验证]");fprintf(logFile,"PAGE bound hwnd=%p\n",window);fflush(logFile);}
}
#endif
