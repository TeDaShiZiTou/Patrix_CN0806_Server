#pragma once
// Retail callbacks stay on the GUI thread and keep the original purchase UI.
static WORD commercePendingGroup;
static BYTE* commerceControl(BYTE* panel,long id) {
    if(!panel)return nullptr;
    auto get=(BYTE* (__thiscall*)(void*,long))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
    return get?get(panel,id):nullptr;
}
static BYTE* commerceSelected(BYTE* combo) {
    if(!combo)return nullptr;
    auto selected=(BYTE* (__thiscall*)(void*))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetSelectedItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@XZ");
    return selected?selected(combo):nullptr;
}
static DWORD commerceSourceItem(BYTE* radio,int category) {
    if(!radio || category<1 || category>4)return 0;
    BYTE* parent=field<BYTE*>(radio,64);BYTE* row=field<BYTE*>(radio,52);
    if(!parent || field<DWORD>(parent,4)!=(DWORD)category || !row)return 0;
    DWORD id=field<DWORD>(row,category<=2?4:16);
    auto item=nativeShopItem(id);
    return item && item->group==category?id:0;
}
static char __stdcall commerceOpen(BYTE* panel,DWORD* event,void* context) {
    if(event[0]!=1 || event[2]!=0)return ((char (__stdcall*)(void*,void*,void*))va(0x466850))(panel,event,context);
    commercePendingGroup=0;
    BYTE* app=field<BYTE*>(va(0x53966c),0);
    if(!app)return 0;
    BYTE* opener=field<BYTE*>(panel,88);BYTE* source=opener?field<BYTE*>(opener,64):nullptr;
    BYTE* radio=source?field<BYTE*>(source,96):nullptr;
    int category=radio && field<BYTE*>(radio,64)?(int)field<DWORD>(field<BYTE*>(radio,64),4):0;
    DWORD id=commerceSourceItem(radio,category);
    // The retail panel's UserData retains the selected radio as a fallback.
    if(!id && source){radio=field<BYTE*>(source,52);category=radio && field<BYTE*>(radio,64)?(int)field<DWORD>(field<BYTE*>(radio,64),4):0;id=commerceSourceItem(radio,category);}
    bool described=false;
    for(BYTE* row=field<BYTE*>(app,2888);row && row!=field<BYTE*>(app,2892);row+=56)
        if(field<DWORD>(row,4)==id){described=true;break;}
    if(!id || !described) {
        if(BYTE* ok=commerceControl(panel,1))field<BYTE>(ok,56)&=~0x20;
        if(logFile){fprintf(logFile,"COMMERCE rejected stale source category=%d id=%lu\n",category,id);fflush(logFile);}
        return 0;
    }
    BYTE* previous=field<BYTE*>(source,96);field<BYTE*>(source,96)=radio;
    char result=((char (__stdcall*)(void*,void*,void*))va(0x466850))(panel,event,context);
    field<BYTE*>(source,96)=previous;
    commercePendingGroup=(WORD)(category<=2?3-category:category);
    BYTE* pane=field<BYTE*>(app,category==1?3628:3624);
    BYTE* combo=commerceControl(pane,1);
    // Recover an empty caption-based lookup with exactly the clicked retail ID.
    if(combo && !commerceSelected(combo)) {
        auto add=(long (__thiscall*)(void*,const wchar_t*,void*,short))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?AddItem@CDXComboBox@RMDXF@@QAEJPB_WPAXF@Z");
        auto select=(long (__thiscall*)(void*,unsigned))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?SetSelectedByIndex@CDXComboBox@RMDXF@@QAEJI@Z");
        auto item=nativeShopItem(id);
        if(item && add && select){add(combo,item->name,(void*)id,-1);select(combo,0);}
    }
    if(!commerceSelected(combo)) {
        commercePendingGroup=0;
        if(BYTE* ok=commerceControl(panel,1))field<BYTE>(ok,56)&=~0x20;
    }
    if(logFile){BYTE* selected=commerceSelected(combo);fprintf(logFile,"COMMERCE bound clicked=%lu group=%u selected=%lu\n",id,commercePendingGroup,selected?field<DWORD>(selected,12):0);fflush(logFile);}
    return result;
}
static char __stdcall commerceConfirm(void*,int result) {
    if(result!=1)return 1;
    BYTE* app=field<BYTE*>(va(0x53966c),0);
    if(!app)return 1;
    BYTE* pane=commercePendingGroup?field<BYTE*>(app,commercePendingGroup==2?3628:3624):nullptr;
    BYTE* selected=commerceSelected(commerceControl(pane,1));
    DWORD id=selected?field<DWORD>(selected,12):0;auto item=nativeShopItem(id);
    WORD group=item?(WORD)(item->group<=2?3-item->group:item->group):0;
    if(!item || group!=commercePendingGroup) {
        if(logFile){fprintf(logFile,"COMMERCE blocked empty or mismatched confirmation\n");fflush(logFile);}
        return 1;
    }
    // Same native request, using the popup's binding instead of the current tab.
    BYTE request[64]={};field<BYTE*>(request,0)=va(0x4fe2b4);field<WORD>(request,4)=0x7023;
    field<WORD>(request,28)=group;field<DWORD>(request,32)=id;
    if(BYTE* ok=commerceControl(field<BYTE*>(pane,64),1))field<BYTE>(ok,56)&=~0x20;
    sendLocal(nullptr,nullptr,request);
    return 1;
}
static void __stdcall commerceChange(int code,int value,BYTE* control,void* context) {
    if(code==513 && !commerceSelected(control))return;
    ((void (__stdcall*)(int,int,void*,void*))va(0x466460))(code,value,control,context);
}
static char __stdcall commerceShopEnter(void* panel,DWORD* event,void* context) {
    char result=((char (__stdcall*)(void*,void*,void*))va(0x46ceb0))(panel,event,context);
    if(event[0]==1 && event[2]==0) {
        BYTE* app=field<BYTE*>(va(0x53966c),0);
        ((void (__thiscall*)(void*))va(0x46d2f0))(app+2832);
    }
    return result;
}
static char __stdcall commerceManageEnter(void* panel,DWORD* event,void* context) {
    char result=((char (__stdcall*)(void*,void*,void*))va(0x45d560))(panel,event,context);
    if(event[0]==1 && event[2]==0) {
        static std::wstring visited;
        if(visited!=accountFile) {
            visited=accountFile;BYTE* app=field<BYTE*>(va(0x53966c),0);
            BYTE* clothing=field<BYTE*>(app,5432+144);BYTE* tab=commerceControl(clothing,1);
            int character=(int)(avatarId/10000000)-11;
            auto select=(void (__thiscall*)(void*,int,bool))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?SetLastClickedIndex@CDXTabIcon@RMDXF@@QAEXH_N@Z");
            if(tab && select && character>=0 && character<5)select(tab,character,true);
        }
    }
    return result;
}
static bool installCommerceCallbacks() {
    // Exact callback assignments in the retail UI initializer (00446CC0).
    const DWORD slots[]={0x447249,0x447253,0x44725d,0x447089,0x446e33};
    const DWORD originals[]={0x466320,0x466850,0x466460,0x46ceb0,0x45d560};
    void* replacements[]={(void*)commerceConfirm,(void*)commerceOpen,(void*)commerceChange,(void*)commerceShopEnter,(void*)commerceManageEnter};
    for(int i=0;i<5;++i)if(field<BYTE*>(va(slots[i]),0)!=va(originals[i]))return false;
    for(int i=0;i<5;++i) {
        DWORD previous=0;if(!VirtualProtect(va(slots[i]),4,PAGE_EXECUTE_READWRITE,&previous))return false;
        field<void*>(va(slots[i]),0)=replacements[i];VirtualProtect(va(slots[i]),4,previous,&previous);
        FlushInstructionCache(GetCurrentProcess(),va(slots[i]),4);
    }
    return true;
}
