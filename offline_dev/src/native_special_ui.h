#pragma once
// Only retail GUI callback assignments are replaced, after a version check.
static WORD specialGiftGroup;
static BYTE* specialUiControl(const wchar_t* group,const wchar_t* key) {
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll"),common=GetModuleHandleW(L"RMCommon.dll");
    auto construct=(void* (__thiscall*)(void*,const wchar_t*,unsigned long))GetProcAddress(common,"??0CRMStringW@RMDXF@@QAE@PB_WK@Z");
    auto destruct=(void (__thiscall*)(void*))GetProcAddress(common,"??1CRMStringW@RMDXF@@QAE@XZ");
    auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalControlManager@CDXControlManager@RMDXF@@SAPAV12@XZ");
    auto lookup=(BYTE* (__thiscall*)(void*,void*,void*))GetProcAddress(gui,"?GetControl@CDXControlManager@RMDXF@@QAEPAVCDXControl@2@ABVCRMStringW@2@0@Z");
    if(!construct || !destruct || !manager || !lookup)return nullptr;
    alignas(4) BYTE g[16]={},k[16]={};construct(g,group,0xffffffff);construct(k,key,0xffffffff);
    BYTE* result=lookup(manager(),g,k);destruct(k);destruct(g);return result;
}
static char __stdcall specialInviteConfirm(void*,int result) {
    if(result!=1)return 1;
    BYTE* edit=specialUiControl(L"AddTeammate",L"NickName");const wchar_t* name=edit?field<const wchar_t*>(edit,124):nullptr;
    NativeAccountRecord target;
    bool found=name && (reborn::lan::configured()?nativeLanMailRecipient(0,ansi(name),target):specialFindAccount(0,ansi(name),target));
    if(!found){specialSay(L"没有找到唯一的角色，请检查角色名和房主连接。");return 0;}
    BYTE request[96]={};field<WORD>(request,4)=0x7096;field<DWORD>(request,28)=target.id;field<DWORD>(request,32)=specialState.team;
    sendLocal(nullptr,nullptr,request);return 1;
}
static void specialUiTick() {
    static bool displaying=false;if(displaying)return;
    std::wstring notice;int popup=0;
    {std::lock_guard<std::mutex> lock(accountMutex);notice.swap(specialNotice);popup=specialPopup;specialPopup=0;}
    displaying=true;
    if(popup) {
        HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
        auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
        auto get=(void* (__thiscall*)(void*,long))GetProcAddress(gui,"?GetPanel@CDXGUIManager@RMDXF@@QBEPAVCDXPanel@2@J@Z");
        auto pop=(DWORD (__thiscall*)(void*,void*,bool,void*))GetProcAddress(gui,"?PopPanel@CDXGUIManager@RMDXF@@QAEKPAVCDXPopupPanel@2@_NPAX@Z");
        if(manager && get && pop){void* m=manager();if(void* panel=get(m,popup))pop(m,panel,true,nullptr);}
    }
    if(!notice.empty())((void (__cdecl*)(const wchar_t*))va(0x435b00))(notice.c_str());
    displaying=false;
}
static void __stdcall specialManageEvent(int code,int value,BYTE* control,void* context) {
    BYTE* panel=control?field<BYTE*>(control,64):nullptr;
    if(code==257 && panel && field<DWORD>(panel,4)==15 && (field<DWORD>(control,4)==9 || field<DWORD>(control,4)==7)) {
        BYTE* owner=field<BYTE*>(panel,96);if(!owner)owner=field<BYTE*>(panel,52);
        BYTE* row=owner?field<BYTE*>(owner,52):nullptr;DWORD id=row?field<DWORD>(row,12):0;
        auto item=nativeShopItem(id);
        if(item && item->group==4) {
            BYTE request[40]={};field<WORD>(request,4)=0x703b;field<DWORD>(request,28)=field<DWORD>(row,4);
            sendLocal(nullptr,nullptr,request);return;
        }
    }
    ((void (__stdcall*)(int,int,void*,void*))va(0x45af60))(code,value,control,context);
}
static char __stdcall specialGiftOpen(BYTE* panel,DWORD* event,void* context) {
    if(event[0]!=1 || event[2]!=0)return 0;
    specialGiftGroup=0;BYTE* app=field<BYTE*>(va(0x53966c),0);
    if(!app)return 0;
    BYTE* opener=field<BYTE*>(panel,88);BYTE* source=opener?field<BYTE*>(opener,64):nullptr;
    BYTE* radio=source?field<BYTE*>(source,96):nullptr;if(!radio && source)radio=field<BYTE*>(source,52);
    BYTE* parent=radio?field<BYTE*>(radio,64):nullptr;int category=parent?(int)field<DWORD>(parent,4):0;
    DWORD id=commerceSourceItem(radio,category);bool described=false;
    for(BYTE* row=field<BYTE*>(app,2888);row && row!=field<BYTE*>(app,2892);row+=56)if(field<DWORD>(row,4)==id){described=true;break;}
    if(!id || !described){if(BYTE* ok=commerceControl(panel,1))field<BYTE>(ok,56)&=~0x20;return 0;}
    BYTE* previous=field<BYTE*>(source,96);field<BYTE*>(source,96)=radio;
    char result=((char (__stdcall*)(void*,void*,void*))va(0x464d30))(panel,event,context);field<BYTE*>(source,96)=previous;
    specialGiftGroup=(WORD)(category<=2?3-category:category);
    BYTE* pane=field<BYTE*>(app,category==1?3660:3656);BYTE* combo=commerceControl(pane,1);
    if(combo && !commerceSelected(combo)) {
        HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
        auto add=(long (__thiscall*)(void*,const wchar_t*,void*,short))GetProcAddress(gui,"?AddItem@CDXComboBox@RMDXF@@QAEJPB_WPAXF@Z");
        auto select=(long (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?SetSelectedByIndex@CDXComboBox@RMDXF@@QAEJI@Z");
        auto item=nativeShopItem(id);
        if(item && add && select){add(combo,item->name,(void*)id,-1);select(combo,0);}
    }
    if(!commerceSelected(combo)){specialGiftGroup=0;if(BYTE* ok=commerceControl(panel,1))field<BYTE>(ok,56)&=~0x20;}
    if(logFile){fprintf(logFile,"SPECIAL gift popup clicked=%lu group=%u\n",id,specialGiftGroup);fflush(logFile);}return result;
}
static void __stdcall specialGiftChange(int code,int value,BYTE* control,void* context) {
    if(code==513 && !commerceSelected(control))return;
    ((void (__stdcall*)(int,int,void*,void*))va(0x464520))(code,value,control,context);
}
static char __stdcall specialGiftConfirm(void*,int result) {
    if(result!=1)return 1;
    BYTE* app=field<BYTE*>(va(0x53966c),0);if(!app)return 0;
    BYTE* pane=specialGiftGroup?field<BYTE*>(app,specialGiftGroup==2?3660:3656):nullptr;
    BYTE* selected=commerceSelected(commerceControl(pane,1));DWORD id=selected?field<DWORD>(selected,12):0;auto item=nativeShopItem(id);
    if(!item || specialGiftGroup!=(item->group<=2?3-item->group:item->group)){specialSay(L"请重新选择要赠送的商品。");return 0;}
    BYTE* edit=field<BYTE*>(app,3672);const wchar_t* name=edit?field<const wchar_t*>(edit,124):nullptr;
    std::string recipient=name?ansi(name):std::string();DWORD target=0;
    if(!field<BYTE>(app,3688)) {
        HMODULE gui=GetModuleHandleW(L"RMGUI.dll");BYTE* list=field<BYTE*>(app,3668);
        auto index=(int (__thiscall*)(void*,int))GetProcAddress(gui,"?GetSelectedIndex@CDXMultiListBox@RMDXF@@QAEHH@Z");
        auto get=(BYTE* (__thiscall*)(void*,int))GetProcAddress(gui,"?GetItem@CDXMultiListBox@RMDXF@@QAEPAUMultiListBoxItem@2@H@Z");
        if(list && index && get){int i=index(list,-1);if(i>=0){BYTE* entry=get(list,i);if(entry)target=field<DWORD>(entry,4);}}
    }
    if(!target && recipient.empty()){specialSay(L"请输入收礼角色的名字。");return 0;}
    std::string message;HMODULE common=GetModuleHandleW(L"RMCommon.dll"),gui=GetModuleHandleW(L"RMGUI.dll");
    auto construct=(void* (__thiscall*)(void*,const wchar_t*,unsigned long))GetProcAddress(common,"??0CRMStringW@RMDXF@@QAE@PB_WK@Z");
    auto destruct=(void (__thiscall*)(void*))GetProcAddress(common,"??1CRMStringW@RMDXF@@QAE@XZ");
    auto getText=(unsigned (__thiscall*)(void*,void*))GetProcAddress(gui,"?GetAllText@CDXTextArea@RMDXF@@QBEIAAVCRMStringW@2@@Z");
    if(construct && destruct && getText && field<void*>(app,3676)) {
        alignas(4) BYTE textValue[16]={};construct(textValue,L"",0xffffffff);getText(field<void*>(app,3676),textValue);
        if(field<const wchar_t*>(textValue,0))message=ansi(field<const wchar_t*>(textValue,0));destruct(textValue);
    }
    BYTE request[112]={};field<WORD>(request,4)=0x7026;field<WORD>(request,28)=specialGiftGroup;field<DWORD>(request,32)=id;field<DWORD>(request,36)=target;text(request+40,recipient);text(request+68,message);
    sendLocal(nullptr,nullptr,request);field<BYTE>(app,3688)=0;return 1;
}
static char __stdcall specialIconConfirm(void*,int result) {
    if(result!=1)return 1;
    BYTE* app=field<BYTE*>(va(0x53966c),0);if(!app)return 0;
    const wchar_t* path=field<const wchar_t*>(app,10100);
    if(!field<DWORD>(app,10104) || !path){specialSay(L"请先选择 PNG/JPG 徽章图片。");return 0;}
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE){specialSay(L"无法读取徽章图片。");return 0;}
    LARGE_INTEGER size={};std::string bytes;DWORD read=0;
    bool ok=GetFileSizeEx(file,&size) && size.QuadPart>0 && size.QuadPart<=4096;
    if(ok){bytes.resize((size_t)size.QuadPart);ok=ReadFile(file,bytes.data(),(DWORD)bytes.size(),&read,nullptr) && read==bytes.size();}CloseHandle(file);
    if(!ok || !specialValidImage(bytes)){specialSay(L"请选择不超过 32×32、4 KB 的有效 PNG/JPG 图片。");return 0;}
    DWORD hash=0;if(!specialCompatibleIcon(bytes,hash)){specialSay(L"无法生成兼容的徽章图片。");return 0;}
    BYTE request[80]={};field<WORD>(request,4)=0x70a6;field<DWORD>(request,28)=specialState.team;field<DWORD>(request,32)=hash;text(request+36,bytes);sendLocal(nullptr,nullptr,request);return 1;
}
static BYTE* enhanceSelectedTarget() {
    BYTE* app=field<BYTE*>(va(0x53966c),0);if(!app)return nullptr;
    BYTE* list=field<BYTE*>(app,5172);if(!list)return nullptr;
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto index=(int (__thiscall*)(void*,int))GetProcAddress(gui,"?GetSelectedIndex@CDXMultiListBox@RMDXF@@QAEHH@Z");
    auto get=(BYTE* (__thiscall*)(void*,int))GetProcAddress(gui,"?GetItem@CDXMultiListBox@RMDXF@@QAEPAUMultiListBoxItem@2@H@Z");
    if(!index || !get)return nullptr;int i=index(list,-1);BYTE* entry=i<0?nullptr:get(list,i);return entry?field<BYTE*>(entry,4):nullptr;
}
static char __stdcall enhanceOpen(BYTE* panel,DWORD* event,void* context) {
    if(event[0]==1 && event[2]==0) {
        BYTE* opener=field<BYTE*>(panel,88);BYTE* source=opener?field<BYTE*>(opener,64):nullptr;BYTE* radio=source?field<BYTE*>(source,96):nullptr;
        BYTE* row=radio?field<BYTE*>(radio,52):nullptr;auto item=row?nativeShopItem(field<DWORD>(row,8)):nullptr;
        if(!item || item->group!=3 || !specialActive(item->id)){if(BYTE* ok=commerceControl(panel,1))field<BYTE>(ok,56)&=~0x20;return 0;}
    }
    return ((char (__stdcall*)(void*,void*,void*))va(0x41cf00))(panel,event,context);
}
static bool __stdcall enhanceConfirm(BYTE* panel,int result) {
    if(result==1 && !enhanceSelectedTarget()){specialSay(L"请先选择符合强化类型的武器或服饰。");return false;}
    return ((bool (__stdcall*)(void*,int))va(0x41c160))(panel,result);
}
static void __stdcall enhanceChange(int code,int value,BYTE* control,void* context) {
    if(code==1794 && !enhanceSelectedTarget())return;
    ((void (__stdcall*)(int,int,void*,void*))va(0x41c960))(code,value,control,context);
}
static bool installSpecialCallbacks() {
    const DWORD slots[]={0x446e3d,0x44729e,0x4472a8,0x4472b2,0x4475f9,0x4473da,0x4473e4,0x4473d0,0x4475a6};
    const DWORD originals[]={0x45af60,0x463ef0,0x464d30,0x464520,0x482f50,0x41cf00,0x41c960,0x41c160,0x471780};
    void* replacements[]={(void*)specialManageEvent,(void*)specialGiftConfirm,(void*)specialGiftOpen,(void*)specialGiftChange,(void*)specialIconConfirm,(void*)enhanceOpen,(void*)enhanceChange,(void*)enhanceConfirm,(void*)specialInviteConfirm};
    for(unsigned i=0;i<_countof(slots);++i)if(field<BYTE*>(va(slots[i]),0)!=va(originals[i]))return false;
    for(unsigned i=0;i<_countof(slots);++i){DWORD previous=0;if(!VirtualProtect(va(slots[i]),4,PAGE_EXECUTE_READWRITE,&previous))return false;field<void*>(va(slots[i]),0)=replacements[i];VirtualProtect(va(slots[i]),4,previous,&previous);FlushInstructionCache(GetCurrentProcess(),va(slots[i]),4);}return true;
}
