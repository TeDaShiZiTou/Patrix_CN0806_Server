#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#define REBORN_PAGE_QA
#include "qa_isolation.h"

static unsigned checks=0,failures=0,dialogShows=0,earlyDialogMessages=0,earlyOrdinaryMessages=0,activationMessages=0;
static bool legacyMode=false;
static bool safeStyle(HWND window){LONG ex=GetWindowLongW(window,GWL_EXSTYLE);return (ex&WS_EX_NOACTIVATE) && (ex&WS_EX_TOOLWINDOW) && !(ex&WS_EX_APPWINDOW);}
static void check(const char* label,bool passed,HWND window=nullptr){
    ++checks;if(!passed)++failures;RECT r={};if(window)GetWindowRect(window,&r);
    printf("{\"check\":\"%s\",\"passed\":%s,\"exstyle\":%lu,\"rect\":[%ld,%ld,%ld,%ld]}\n",label,passed?"true":"false",window?(DWORD)GetWindowLongW(window,GWL_EXSTYLE):0,r.left,r.top,r.right,r.bottom);
}
static void checkWindow(const char* label,HWND window){RECT r={};bool rectangle=window && GetWindowRect(window,&r) && r.left==-20000 && r.top==-20000;check(label,window && rectangle && safeStyle(window),window);}
static LRESULT CALLBACK observeWindowMessages(int code,WPARAM wp,LPARAM lp){
    if(code>=0){auto message=(CWPSTRUCT*)lp;
    if((message->message==WM_ACTIVATE && LOWORD(message->wParam)!=WA_INACTIVE) || (message->message==WM_NCACTIVATE && message->wParam))++activationMessages;
    if(message->message==WM_NCCREATE && !(GetWindowLongW(message->hwnd,GWL_STYLE)&WS_CHILD)){
        wchar_t type[64]={};GetClassNameW(message->hwnd,type,64);
        if(!wcscmp(type,L"#32770")){++earlyDialogMessages;check(legacyMode?"legacy dialog safe before WM_NCCREATE":"USER32 dialog safe before WM_NCCREATE",safeStyle(message->hwnd),message->hwnd);}
        if(!wcscmp(type,L"PatrixIsolationProbe")){++earlyOrdinaryMessages;check("ordinary window safe before WM_NCCREATE",safeStyle(message->hwnd),message->hwnd);}
    }}
    return CallNextHookEx(nullptr,code,wp,lp);
}
static void* importAddress(const char* requested){
    BYTE* base=(BYTE*)GetModuleHandleW(nullptr);auto nt=(IMAGE_NT_HEADERS*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
    auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for(auto entry=(IMAGE_IMPORT_DESCRIPTOR*)(base+dir.VirtualAddress);entry->Name;++entry){
        if(!entry->OriginalFirstThunk)continue;auto names=(IMAGE_THUNK_DATA*)(base+entry->OriginalFirstThunk),values=(IMAGE_THUNK_DATA*)(base+entry->FirstThunk);
        for(;names->u1.AddressOfData;++names,++values){if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
            const char* name=(const char*)((IMAGE_IMPORT_BY_NAME*)(base+names->u1.AddressOfData))->Name;if(!strcmp(name,requested))return (void*)values->u1.Function;
        }
    }return nullptr;
}
static void checkImport(const char* name,void* expected){char label[128];sprintf_s(label,"QA IAT intercepts %s without calling global input",name);check(label,importAddress(name)==expected);}
static LRESULT CALLBACK legacyHook(int code,WPARAM wp,LPARAM lp){
    if(code==HCBT_ACTIVATE)return 1;
    if(code==HCBT_CREATEWND){auto create=((CBT_CREATEWND*)lp)->lpcs;if(!(create->style&WS_CHILD)){create->x=-20000;create->y=-20000;create->dwExStyle=qaExtendedStyle(create->dwExStyle);}}
    return CallNextHookEx(nullptr,code,wp,lp);
}
static std::vector<WORD> dialogTemplate(){
    std::vector<WORD> data;auto dword=[&](DWORD value){data.push_back((WORD)value);data.push_back((WORD)(value>>16));};
    dword(WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|WS_VISIBLE);dword(WS_EX_APPWINDOW|WS_EX_CONTROLPARENT);
    data.push_back(0);data.push_back(100);data.push_back(100);data.push_back(300);data.push_back(200);
    data.push_back(0);data.push_back(0);for(const wchar_t* title=L"QA internal dialog";;++title){data.push_back(*title);if(!*title)break;}return data;
}
static INT_PTR CALLBACK dialogProc(HWND window,UINT message,WPARAM,LPARAM){
    if(message==WM_INITDIALOG){check(legacyMode?"legacy dialog safe before init":"USER32 dialog safe before init",safeStyle(window),window);return FALSE;}
    if(message==WM_SHOWWINDOW){++dialogShows;check(legacyMode?"legacy dialog safe before show":"USER32 dialog safe before show",safeStyle(window),window);}
    return FALSE;
}
int main(int argc,char** argv){
    if(argc<2)return 2;FILE* file=nullptr;if(freopen_s(&file,argv[1],"w",stdout)!=0)return 2;setvbuf(stdout,nullptr,_IONBF,0);
    legacyMode=argc>2 && !strcmp(argv[2],"--legacy");
    // Keep these references observable so every critical API has a real IAT
    // entry to inspect. Global input APIs are never called by this probe.
    const void* retainedImports[]={(void*)SetForegroundWindow,(void*)SetActiveWindow,(void*)SetFocus,(void*)BringWindowToTop,
        (void*)SetCursorPos,(void*)keybd_event,(void*)mouse_event,(void*)SendInput,(void*)SetCapture,(void*)ReleaseCapture,(void*)GetCapture,(void*)ClipCursor};
    bool importsPresent=true;for(auto pointer:retainedImports)importsPresent=importsPresent && pointer!=nullptr;check("critical imports are retained for address-only verification",importsPresent);
    HHOOK observation=SetWindowsHookExW(WH_CALLWNDPROC,observeWindowMessages,nullptr,GetCurrentThreadId());check("message observation hook installed before window creation",observation!=nullptr);
    HHOOK legacy=nullptr;if(legacyMode)legacy=SetWindowsHookExW(WH_CBT,legacyHook,nullptr,GetCurrentThreadId());else installQaIsolation();
    check("thread-local CBT hook installed",legacyMode?legacy!=nullptr:qaWindowHook!=nullptr);
    if(!legacyMode){
        HHOOK first=qaWindowHook;installQaIsolation();check("same-thread repeated installation retains one CBT handle",first==qaWindowHook && qaHookThread==GetCurrentThreadId());
        checkImport("SetForegroundWindow",(void*)qaForeground);checkImport("SetActiveWindow",(void*)qaActive);checkImport("SetFocus",(void*)qaFocus);checkImport("BringWindowToTop",(void*)qaBringToTop);
        checkImport("SetCursorPos",(void*)qaCursor);checkImport("keybd_event",(void*)qaKeyEvent);checkImport("mouse_event",(void*)qaMouseEvent);checkImport("SendInput",(void*)qaSendInput);
        checkImport("SetCapture",(void*)qaCapture);checkImport("ReleaseCapture",(void*)qaReleaseCapture);checkImport("GetCapture",(void*)qaGetCapture);checkImport("ClipCursor",(void*)qaClip);
        checkImport("ShowWindow",(void*)qaShow);checkImport("ShowWindowAsync",(void*)qaShow);
    }
    auto source=dialogTemplate();HWND dialog=CreateDialogIndirectParamW(GetModuleHandleW(nullptr),(DLGTEMPLATE*)source.data(),nullptr,dialogProc,0);
    checkWindow(legacyMode?"legacy internal visible dialog":"USER32 internal visible dialog",dialog);
    check("USER32 internal show callback observed",dialogShows>0,dialog);
    check("USER32 dialog was observed before WM_NCCREATE dispatch",earlyDialogMessages>0,dialog);
    if(dialog)DestroyWindow(dialog);
    if(!legacyMode){
        WNDCLASSW cls={};cls.lpfnWndProc=DefWindowProcW;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"PatrixIsolationProbe";RegisterClassW(&cls);
        HWND window=CreateWindowExW(WS_EX_APPWINDOW,cls.lpszClassName,L"QA ordinary window",WS_OVERLAPPEDWINDOW|WS_VISIBLE,150,150,640,480,nullptr,nullptr,cls.hInstance,nullptr);
        checkWindow("ordinary visible top-level creation",window);
        check("ordinary window was observed before WM_NCCREATE dispatch",earlyOrdinaryMessages>0,window);
        auto realActive=(decltype(&SetActiveWindow))GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetActiveWindow");
        HWND activeBefore=GetActiveWindow();realActive(window);check("CBT rejects explicit activation inside private test desktop",GetActiveWindow()==activeBefore,window);
        HWND child=CreateWindowExW(0,L"STATIC",L"QA child",WS_CHILD|WS_VISIBLE,17,23,100,40,window,nullptr,cls.hInstance,nullptr);
        RECT childRect={};GetWindowRect(child,&childRect);POINT point={childRect.left,childRect.top};ScreenToClient(window,&point);
        check("child style and client-relative position preserved",child && GetParent(child)==window && !(GetWindowLongW(child,GWL_EXSTYLE)&(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_APPWINDOW)) && point.x==17 && point.y==23,child);
        SetWindowLongW(window,GWL_EXSTYLE,WS_EX_APPWINDOW|WS_EX_CONTROLPARENT);checkWindow("application exstyle overwrite remains isolated",window);
        auto realStyle=(decltype(&SetWindowLongW))GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowLongW");
        realStyle(window,GWL_EXSTYLE,WS_EX_APPWINDOW|WS_EX_CONTROLPARENT);ShowWindow(window,SW_SHOW);checkWindow("show stamps style after internal overwrite",window);
        realStyle(window,GWL_EXSTYLE,WS_EX_APPWINDOW|WS_EX_CONTROLPARENT);SetWindowPos(window,HWND_TOP,200,200,700,500,SWP_SHOWWINDOW);checkWindow("position stamps style after internal overwrite",window);
        MoveWindow(window,400,400,800,600,TRUE);checkWindow("move retains offscreen position",window);
        ShowWindow(window,SW_HIDE);ShowWindowAsync(window,SW_RESTORE);checkWindow("async restore retains noactivation",window);
        const int minimizeCommands[]={SW_MINIMIZE,SW_SHOWMINIMIZED,SW_SHOWMINNOACTIVE,SW_FORCEMINIMIZE};
        const char* minimizeNames[]={"SW_MINIMIZE","SW_SHOWMINIMIZED","SW_SHOWMINNOACTIVE","SW_FORCEMINIMIZE"};
        for(int async=0;async<2;++async)for(unsigned i=0;i<sizeof(minimizeCommands)/sizeof(minimizeCommands[0]);++i){
            ShowWindow(window,SW_SHOW);
            if(async)ShowWindowAsync(window,minimizeCommands[i]);else ShowWindow(window,minimizeCommands[i]);
            char label[160];sprintf_s(label,"%s %s hides without desktop icon arrangement",async?"ShowWindowAsync":"ShowWindow",minimizeNames[i]);
            check(label,!IsWindowVisible(window) && !IsIconic(window) && safeStyle(window),window);
            sprintf_s(label,"%s %s retains offscreen rectangle",async?"ShowWindowAsync":"ShowWindow",minimizeNames[i]);checkWindow(label,window);
            if(async)ShowWindowAsync(window,SW_RESTORE);else ShowWindow(window,SW_RESTORE);
            sprintf_s(label,"%s restore after %s is visible offscreen",async?"ShowWindowAsync":"ShowWindow",minimizeNames[i]);
            RECT restored={};bool offscreen=GetWindowRect(window,&restored) && restored.left==-20000 && restored.top==-20000;
            check(label,IsWindowVisible(window) && !IsIconic(window) && safeStyle(window) && offscreen,window);
        }
        if(window)DestroyWindow(window);UnregisterClassW(cls.lpszClassName,cls.hInstance);
    }
    if(legacy)UnhookWindowsHookEx(legacy);
    check("no activating WM_ACTIVATE or WM_NCACTIVATE was delivered",activationMessages==0);
    if(observation)UnhookWindowsHookEx(observation);
    printf("{\"summary\":true,\"legacy\":%s,\"checks\":%u,\"failures\":%u}\n",legacyMode?"true":"false",checks,failures);return failures?1:0;
}
