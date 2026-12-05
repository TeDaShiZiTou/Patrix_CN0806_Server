#pragma once
#ifdef REBORN_IME_QA
#include <imm.h>
#include <intrin.h>
static decltype(&ImmAssociateContext) qaImeAssociateOriginal;
static HIMC WINAPI qaImeAssociate(HWND window,HIMC context) {
    fprintf(logFile,"QA IME associate window=%p context=%p callerRVA=%lx\n",window,context,(DWORD)((BYTE*)_ReturnAddress()-(BYTE*)GetModuleHandleW(L"RMGUI.dll")));fflush(logFile);
    if(!context){void* frames[12]={};USHORT count=CaptureStackBackTrace(0,12,frames,nullptr);for(USHORT i=0;i<count;++i){HMODULE module=nullptr;char path[MAX_PATH]={};GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)frames[i],&module);GetModuleFileNameA(module,path,MAX_PATH);fprintf(logFile,"QA IME stack %s +%lx\n",path,(DWORD)((BYTE*)frames[i]-(BYTE*)module));}fflush(logFile);}
    return qaImeAssociateOriginal(window,context);
}
static BYTE* qaImeEdit;
static void (__thiscall* qaImeOriginalFocus)(void*);
static void __fastcall qaImeFocus(BYTE* edit,void*) {
    BYTE* gui=(BYTE*)GetModuleHandleW(L"RMGUI.dll");void** associate=(void**)(gui+0xb3114);DWORD protection;
    if(*associate!=(void*)qaImeAssociate && VirtualProtect(associate,4,PAGE_READWRITE,&protection)){
        qaImeAssociateOriginal=(decltype(qaImeAssociateOriginal))*associate;*associate=(void*)qaImeAssociate;VirtualProtect(associate,4,protection,&protection);
    }
    qaImeEdit=edit;qaImeOriginalFocus(edit);
    fprintf(logFile,"QA IME focus edit=%p\n",edit);fflush(logFile);
}
static void qaImeInstall() {
    BYTE* gui=(BYTE*)GetModuleHandleW(L"RMGUI.dll");if(!gui)return;
    DWORD protection;void** associate=(void**)(gui+0xb3114);qaImeAssociateOriginal=(decltype(qaImeAssociateOriginal))*associate;
    if(VirtualProtect(associate,4,PAGE_READWRITE,&protection)){*associate=(void*)qaImeAssociate;VirtualProtect(associate,4,protection,&protection);}
    qaImeOriginalFocus=(decltype(qaImeOriginalFocus))GetProcAddress((HMODULE)gui,"?OnFocusIn@CDXIMEEditBox@RMDXF@@UAEXXZ");
    auto nt=(IMAGE_NT_HEADERS*)(gui+((IMAGE_DOS_HEADER*)gui)->e_lfanew);
    for(auto section=IMAGE_FIRST_SECTION(nt);section<IMAGE_FIRST_SECTION(nt)+nt->FileHeader.NumberOfSections;++section) {
        if(memcmp(section->Name,".rdata",6))continue;
        for(DWORD offset=0;offset+4<=section->Misc.VirtualSize;offset+=4) {
            DWORD* entry=(DWORD*)(gui+section->VirtualAddress+offset);
            if(*entry!=(DWORD)qaImeOriginalFocus)continue;
            DWORD old;if(VirtualProtect(entry,4,PAGE_READWRITE,&old)){*entry=(DWORD)qaImeFocus;VirtualProtect(entry,4,old,&old);}
        }
    }
}
static HWND qaImeWindow;
static WNDPROC qaImeWindowOriginal;
static LRESULT CALLBACK qaImeWindowProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_APP+0x3b0) {
        HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
        auto getWindow=(HWND (__cdecl*)())GetProcAddress(gui,"?GetHWnd@CRMUnicodeIME@RMDXF@@SAPAUHWND__@@XZ");
        if(wp==7) {
            HWND imeTarget=getWindow();BOOL restored=ImmAssociateContextEx(imeTarget,nullptr,IACE_DEFAULT);HIMC context=ImmGetContext(imeTarget);
            if(context){*((HIMC*)((BYTE*)gui+0xb4bb0))=context;ImmReleaseContext(imeTarget,context);}
            fprintf(logFile,"QA IME restore default=%d context=%p\n",restored,context);fflush(logFile);
            if(qaImeEdit)qaImeOriginalFocus(qaImeEdit);
        }
        if(wp==4 || wp==5 || wp==6) {
            HMODULE common=GetModuleHandleW(L"RMCommon.dll");
            auto construct=(void* (__thiscall*)(void*,const wchar_t*,unsigned long))GetProcAddress(common,"??0CRMStringW@RMDXF@@QAE@PB_WK@Z");
            auto destruct=(void (__thiscall*)(void*))GetProcAddress(common,"??1CRMStringW@RMDXF@@QAE@XZ");
            auto manager=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalControlManager@CDXControlManager@RMDXF@@SAPAV12@XZ");
            auto lookup=(BYTE* (__thiscall*)(void*,void*,void*))GetProcAddress(gui,"?GetControl@CDXControlManager@RMDXF@@QAEPAVCDXControl@2@ABVCRMStringW@2@0@Z");
            auto focus=(void (__thiscall*)(void*))GetProcAddress(gui,"?RequestFocusFromPanel@CDXControl@RMDXF@@QAEXXZ");
            alignas(4) BYTE group[64]={},key[64]={};
            construct(group,wp==4?L"Chat":wp==5?L"NewRoom":L"FreeGameUI",0xffffffff);
            construct(key,wp==4?L"InputString":wp==5?L"RoomName":L"CreateRoom",0xffffffff);
            BYTE* control=lookup(manager(),group,key);
            fprintf(logFile,"QA IME lookup command=%u control=%p\n",(unsigned)wp,control);fflush(logFile);
            if(control) {
                BYTE* ancestors[32]={};int count=0;
                for(BYTE* node=control;node && count<32;node=*(BYTE**)(node+64))ancestors[count++]=node;
                while(count)focus(ancestors[--count]);
            }
            destruct(key);destruct(group);
        }
        if(wp==3) {
            alignas(4) BYTE request[200]={};*(DWORD*)(request+28)=1;
            *(WORD*)(request+4)=0x2017;sendLocal(nullptr,nullptr,request);
            *(WORD*)(request+4)=0x2031;sendLocal(nullptr,nullptr,request);
        }
        if(wp==1 && qaImeEdit) {
            auto clear=(void (__thiscall*)(void*,const wchar_t*,bool))GetProcAddress(gui,"?SetText@CDXEditBox@RMDXF@@QAEXPB_W_N@Z");
            clear(qaImeEdit,L"",false);
        }
        if(wp==8) {
            auto getGui=(void* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            auto closePopups=(void (__thiscall*)(void*))GetProcAddress(gui,"?UnregisterAllPopupPanels@CDXGUIManager@RMDXF@@QAEXXZ");
            if(getGui && closePopups) {
                void* mgr=getGui();
                if(mgr)closePopups(mgr);
                fprintf(logFile,"QA IME dismissed popups mgr=%p\n",mgr);fflush(logFile);
            }
        }
        HWND imeWindow=getWindow();
        if(wp==2) {
            HKL layouts[32];int count=GetKeyboardLayoutList(32,layouts);
            for(int i=0;i<count;++i)if(LOWORD((DWORD_PTR)layouts[i])==0x804)ActivateKeyboardLayout(layouts[i],0);
            auto check=(void (__cdecl*)())GetProcAddress(gui,"?CheckInputLocale@CRMUnicodeIME@RMDXF@@SAXXZ");check();
            auto checkToggle=(void (__cdecl*)())GetProcAddress(gui,"?CheckToggleState@CRMUnicodeIME@RMDXF@@SAXXZ");
            if(checkToggle)checkToggle();
            HIMC context=ImmGetContext(imeWindow);
            if(context){ImmSetOpenStatus(context,TRUE);ImmSetConversionStatus(context,IME_CMODE_NATIVE,0);ImmReleaseContext(imeWindow,context);}
            if(checkToggle)checkToggle();
        }
        if(wp==9) {
            HIMC context=ImmGetContext(imeWindow);
            BOOL setOk=FALSE,completeOk=FALSE;DWORD errSet=0,errComp=0;
            LONG compBytes=0,resBytes=0;
            const wchar_t sample[]=L"\x4E2D\x6587\x804A\x5929\x6D4B\x8BD5"; // 中文聊天测试
            if(context) {
                ImmSetOpenStatus(context,TRUE);
                ImmSetConversionStatus(context,IME_CMODE_NATIVE,0);
                setOk=ImmSetCompositionStringW(context,SCS_SETSTR,(LPVOID)sample,(DWORD)(wcslen(sample)*sizeof(wchar_t)),nullptr,0);
                errSet=GetLastError();
                compBytes=ImmGetCompositionStringW(context,GCS_COMPSTR,nullptr,0);
                completeOk=ImmNotifyIME(context,NI_COMPOSITIONSTR,CPS_COMPLETE,0);
                errComp=GetLastError();
                resBytes=ImmGetCompositionStringW(context,GCS_RESULTSTR,nullptr,0);
                ImmReleaseContext(imeWindow,context);
            }
            fprintf(logFile,"QA IME commit-api window=%p imeWindow=%p context=%p setOk=%d errSet=%lu compBytes=%ld completeOk=%d errComp=%lu resBytes=%ld\n",
                window,imeWindow,context,setOk,errSet,compBytes,completeOk,errComp,resBytes);fflush(logFile);
            if(resBytes>0 && imeWindow) {
                // Offscreen QA windows never take OS focus (qa_isolation blocks SetFocus),
                // so dispatch WM_IME_COMPOSITION(GCS_RESULTSTR) directly through the window proc
                // while the real OS hIMC holds the committed UTF-16 GCS_RESULTSTR buffer.
                SendMessageW(imeWindow,WM_IME_STARTCOMPOSITION,0,0);
                SendMessageW(imeWindow,WM_IME_COMPOSITION,0,GCS_RESULTSTR);
                SendMessageW(imeWindow,WM_IME_ENDCOMPOSITION,0,0);
            }
        }
        auto getImeState=(int (__cdecl*)())GetProcAddress(gui,"?GetImeState@CRMUnicodeIME@RMDXF@@SA?AW4IMESTATE@12@XZ");
        auto getIndicator=(wchar_t* (__cdecl*)())GetProcAddress(gui,"?GetCurrentIndicatorString@CRMUnicodeIME@RMDXF@@SAPA_WXZ");
        char indUtf8[64]={};
        if(getIndicator){wchar_t* ind=getIndicator();if(ind)WideCharToMultiByte(CP_UTF8,0,ind,-1,indUtf8,sizeof(indUtf8),nullptr,nullptr);}
        HIMC context=ImmGetContext(imeWindow);
        fprintf(logFile,"QA IME state edit=%p hwnd=%p enabled=%u cached=%p context=%p open=%d imeState=%d indicator=%s layout=%p",
            qaImeEdit,imeWindow,*((BYTE*)gui+0xb4bb8),*((void**)((BYTE*)gui+0xb4bb0)),context,context?ImmGetOpenStatus(context):0,
            getImeState?getImeState():-1,indUtf8,GetKeyboardLayout(0));
        if(qaImeEdit) {
            wchar_t* value=*(wchar_t**)(qaImeEdit+124);
            char utf8[1024]={};if(value)WideCharToMultiByte(CP_UTF8,0,value,-1,utf8,sizeof(utf8),nullptr,nullptr);
            fprintf(logFile," text=%s",utf8);
            auto getGui=(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ");
            BYTE* mgr=getGui?getGui():nullptr;
            BYTE* p0=mgr?*(BYTE**)(mgr+0x200):nullptr;
            BYTE* p1=mgr?*(BYTE**)(mgr+0x204):nullptr;
            BYTE* popBeg=mgr?*(BYTE**)(mgr+0x20c):nullptr;
            BYTE* popEnd=mgr?*(BYTE**)(mgr+0x210):nullptr;
            int popCount=(popBeg && popEnd>=popBeg)?(int)((popEnd-popBeg)/4):0;
            fprintf(logFile," diag[f38=%02x f3a=%02x f140=%02x ct=%lx p0=%p p1=%p pop=%d",
                qaImeEdit[0x38],qaImeEdit[0x3a],qaImeEdit[0x140],*(DWORD*)(qaImeEdit+0x16c),p0,p1,popCount);
            int d=0;
            for(BYTE* n=qaImeEdit;n && d<8;n=*(BYTE**)(n+0x40),++d) {
                BYTE* foc=*(BYTE**)(n+0xd4);
                fprintf(logFile," anc%d=%p(f38=%02x,f3a=%02x,d4=%p)",d,n,n[0x38],n[0x3a],foc);
            }
            fprintf(logFile,"]");
        }
        fprintf(logFile,"\n");fflush(logFile);
        if(context)ImmReleaseContext(imeWindow,context);
        return 0;
    }
    if((message>=WM_IME_STARTCOMPOSITION && message<=WM_IME_COMPOSITION) || message==WM_IME_NOTIFY || message==WM_CHAR) {fprintf(logFile,"QA IME message=%x wp=%lx flags=%lx\n",message,(DWORD)wp,(DWORD)lp);fflush(logFile);}
    LRESULT result=CallWindowProcW(qaImeWindowOriginal,window,message,wp,lp);
    if(message==WM_NCDESTROY){qaImeWindow=nullptr;qaImeEdit=nullptr;}
    return result;
}
static void qaImeBind(HWND window) {
    if(qaImeWindow)return;
    qaImeWindowOriginal=(WNDPROC)GetWindowLongPtrW(window,GWLP_WNDPROC);
    if(SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)qaImeWindowProc))qaImeWindow=window;
}
#endif
