#pragma once
// Retail room SendMail writes its target into Mail+128 (the Send button).
// Send reads Mail+132 (the recipient edit). Correct this one native call.
static LONG __fastcall nativeRoomMailRecipient(void*,void*,const wchar_t* name) {
    BYTE* app=field<BYTE*>(va(0x53966c),0);
    BYTE* edit=app?field<BYTE*>(app,9640+132):nullptr;
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto set=gui?(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z"):nullptr;
    if(edit && set)set(edit,name?name:L"",false);
    return 0;
}
static bool installNativeRoomMailRecipient() {
    BYTE* call=va(0x46275f);
    const BYTE expected[]={0xff,0x15,0xc8,0x49,0x4f,0x00};
    if(memcmp(call,expected,sizeof(expected)))return false;
    BYTE replacement[6]={0xe8,0,0,0,0,0x90};
    *(DWORD*)(replacement+1)=(DWORD)((BYTE*)nativeRoomMailRecipient-(call+5));
    DWORD protection=0;
    if(!VirtualProtect(call,sizeof(replacement),PAGE_EXECUTE_READWRITE,&protection))return false;
    memcpy(call,replacement,sizeof(replacement));
    VirtualProtect(call,sizeof(replacement),protection,&protection);
    FlushInstructionCache(GetCurrentProcess(),call,sizeof(replacement));return true;
}
