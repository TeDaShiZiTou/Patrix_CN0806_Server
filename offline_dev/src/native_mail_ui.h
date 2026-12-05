#pragma once
static DWORD nativeMailTotalPages(DWORD count){return count?(count-1)/8+1:1;}
static const LONG nativeMailPageLabelId=27488;
static void updateNativeMailPageLabel(BYTE* mail) {
    BYTE* panel=field<BYTE*>(mail,16);HMODULE gui=GetModuleHandleW(L"RMGUI.dll");if(!panel || !gui)return;
    auto get=(BYTE* (__thiscall*)(void*,LONG))GetProcAddress(gui,"?GetControl@CDXPanel@RMDXF@@QBEPAVCDXControl@2@J@Z");
    auto visible=(void (__thiscall*)(void*,bool))GetProcAddress(gui,"?SetVisible@CDXControl@RMDXF@@QAEX_N@Z");
    auto set=(LONG (__thiscall*)(void*,const wchar_t*))GetProcAddress(gui,"?SetText@CDXStatic@RMDXF@@QAEJPB_W@Z");
    if(!get || !visible || !set)return;
    DWORD count=field<DWORD>(mail,108),pages=nativeMailTotalPages(count);bool extended=pages>99;
    // Retail 4362B0 rejects either value above 99 and only has two sprite
    // digits per number. Preserve that renderer for small inboxes.
    for(LONG id=10001;id<=10005;++id){BYTE* digit=get(panel,id);if(digit)visible(digit,!extended && count!=0);}
    BYTE* label=get(panel,nativeMailPageLabelId);
    if(!extended){if(label)visible(label,false);return;}
    if(!label){
        auto create=(BYTE* (__cdecl*)(int,void*))GetProcAddress(gui,"?CreateAControl@CDXControl@RMDXF@@SAPAV12@W4CONTROL_TYPE@2@PAVCDXPanel@2@@Z");
        auto add=(LONG (__thiscall*)(void*,void*))GetProcAddress(gui,"?AddControl@CDXPanel@RMDXF@@UAEJPAVCDXControl@2@@Z");
        auto size=(void (__thiscall*)(void*,LONG,LONG))GetProcAddress(gui,"?SetSize@CDXControl@RMDXF@@QAEXJJ@Z");
        auto location=(void (__thiscall*)(void*,LONG,LONG))GetProcAddress(gui,"?SetLocation@CDXControl@RMDXF@@QAEXJJ@Z");
        auto font=(void (__thiscall*)(void*,int,DWORD,DWORD))GetProcAddress(gui,"?SetFont@CDXControl@RMDXF@@QAEXHKK@Z");
        if(!create || !add || !size || !location || !font)return;
        // Factory case 6 constructs the retail CDXStatic; panel owns it.
        label=create(6,panel);if(!label)return;field<LONG>(label,4)=nativeMailPageLabelId;
        size(label,72,30);location(label,242,242);font(label,0,0xffffb400,DT_CENTER|DT_VCENTER|DT_SINGLELINE);add(panel,label);
    }
    wchar_t text[32];swprintf_s(text,L"%lu/%lu",field<DWORD>(mail,120),pages);set(label,text);visible(label,true);
}
// Keep retail rendering, icons and eight-row paging; clamp its stale offset
// after a tail deletion/clear or a shorter refreshed response.
static void normalizeNativeMailPage(BYTE* mail) {
    BYTE* first=field<BYTE*>(mail,68);BYTE* last=field<BYTE*>(mail,72);
    DWORD count=first && last>=first?(DWORD)(last-first)/156:0;
    DWORD lastOffset=count?((count-1)/8)*8:0;
    DWORD offset=min(field<DWORD>(mail,104),lastOffset);
    offset=(offset/8)*8;field<DWORD>(mail,104)=offset;field<DWORD>(mail,120)=offset/8+1;
}
static void __fastcall nativeMailPage(BYTE* mail,void*) {
    normalizeNativeMailPage(mail);
    ((void (__thiscall*)(void*))va(0x433020))(mail);
    updateNativeMailPageLabel(mail);
}
static bool installNativeMailPaging() {
    const DWORD calls[]={0x43419f,0x43447a,0x434e0e,0x434e7d,0x43551c,0x45374d};
    // Preflight every call before changing any: all six retail callers must
    // still be direct calls to this exact mailbox renderer.
    for(DWORD address:calls){BYTE* call=va(address);
        if(call[0]!=0xe8 || call+5+field<LONG>(call,1)!=va(0x433020))return false;}
    DWORD protections[_countof(calls)]={};unsigned prepared=0;
    for(DWORD address:calls){if(!VirtualProtect(va(address),5,PAGE_EXECUTE_READWRITE,&protections[prepared])){
            while(prepared){--prepared;DWORD ignored;VirtualProtect(va(calls[prepared]),5,protections[prepared],&ignored);}return false;}++prepared;}
    for(DWORD address:calls){BYTE* call=va(address);
        field<DWORD>(call,1)=(DWORD)((BYTE*)nativeMailPage-(call+5));FlushInstructionCache(GetCurrentProcess(),call,5);}
    // Several callers share a page. Write every call before restoring it, then
    // unwind in reverse so the earliest original protection wins on that page.
    while(prepared){--prepared;DWORD ignored;VirtualProtect(va(calls[prepared]),5,protections[prepared],&ignored);}
    return true;
}
