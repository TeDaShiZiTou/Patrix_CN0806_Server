#pragma once
#if defined(REBORN_LOCAL_PVP_QA) || defined(REBORN_PAGE_QA) || defined(REBORN_GUNPLAY_QA) || defined(REBORN_SPREAD_HOST_QA) || defined(REBORN_WINDOW_ISOLATION_QA)
#include <tlhelp32.h>
static HHOOK qaWindowHook;
static DWORD qaHookThread;
static LONG qaExtendedStyle(LONG style) {return (style&~WS_EX_APPWINDOW)|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW;}
static void qaStampWindowStyle(HWND window) {
    if(!IsWindow(window) || (GetWindowLongW(window,GWL_STYLE)&WS_CHILD))return;
    static auto original=(decltype(&SetWindowLongW))GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowLongW");
    LONG style=GetWindowLongW(window,GWL_EXSTYLE),safe=qaExtendedStyle(style);
    if(style!=safe)original(window,GWL_EXSTYLE,safe);
}
static LRESULT CALLBACK qaWindowCreate(int code,WPARAM wp,LPARAM lp) {
    if(code==HCBT_ACTIVATE)return 1;
    if(code==HCBT_CREATEWND){auto c=((CBT_CREATEWND*)lp)->lpcs;if(!(c->style&WS_CHILD)){c->x=-20000;c->y=-20000;c->dwExStyle=qaExtendedStyle(c->dwExStyle);}}
    LRESULT next=CallNextHookEx(qaWindowHook,code,wp,lp);
    // Dialog manager uses USER32 internally, bypassing application imports.
    // Stamp the allocated HWND after the CBT chain; CREATESTRUCT exstyle edits
    // alone are not retained by every retail dialog creation path.
    if(code==HCBT_CREATEWND && !next)qaStampWindowStyle((HWND)wp);
    return next;
}
static BOOL WINAPI qaForeground(HWND){return TRUE;}
static HWND WINAPI qaActive(HWND){return nullptr;}
static HWND WINAPI qaFocus(HWND){return nullptr;}
static BOOL WINAPI qaBringToTop(HWND){return TRUE;}
static BOOL WINAPI qaCursor(int,int){return TRUE;}
// RMGUI imports keybd_event for text input. Background QA must never inject
// into the shared input stream, even when the native edit control asks for it.
static void WINAPI qaKeyEvent(BYTE,BYTE,DWORD,ULONG_PTR){}
static void WINAPI qaMouseEvent(DWORD,DWORD,DWORD,DWORD,ULONG_PTR){}
static UINT WINAPI qaSendInput(UINT,LPINPUT,int){return 0;}
// Capture and pointer coordinates stay inside this disposable QA process.
// Native context-menu input can run without taking the user's mouse capture.
static HWND qaCapturedWindow;
static bool qaVirtualCursor;
static POINT qaVirtualPoint={};
static HWND WINAPI qaCapture(HWND window){HWND previous=qaCapturedWindow;qaCapturedWindow=window;return previous;}
static BOOL WINAPI qaReleaseCapture(){qaCapturedWindow=nullptr;return TRUE;}
static HWND WINAPI qaGetCapture(){return qaCapturedWindow;}
static BOOL WINAPI qaGetCursor(LPPOINT point) {
    if(qaVirtualCursor && point){*point=qaVirtualPoint;return TRUE;}
    static auto original=(decltype(&GetCursorPos))GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetCursorPos");
    return original(point);
}
static BOOL WINAPI qaClip(const RECT*){return TRUE;}
static HWND WINAPI qaCreateW(DWORD ex,LPCWSTR cls,LPCWSTR title,DWORD style,int x,int y,int cx,int cy,HWND parent,HMENU menu,HINSTANCE instance,LPVOID param) {
    static auto fn=(decltype(&CreateWindowExW))GetProcAddress(GetModuleHandleW(L"user32.dll"),"CreateWindowExW");
    if(!(style&WS_CHILD)){x=-20000;y=-20000;ex=qaExtendedStyle(ex);}return fn(ex,cls,title,style,x,y,cx,cy,parent,menu,instance,param);
}
static HWND WINAPI qaCreateA(DWORD ex,LPCSTR cls,LPCSTR title,DWORD style,int x,int y,int cx,int cy,HWND parent,HMENU menu,HINSTANCE instance,LPVOID param) {
    static auto fn=(decltype(&CreateWindowExA))GetProcAddress(GetModuleHandleW(L"user32.dll"),"CreateWindowExA");
    if(!(style&WS_CHILD)){x=-20000;y=-20000;ex=qaExtendedStyle(ex);}return fn(ex,cls,title,style,x,y,cx,cy,parent,menu,instance,param);
}
static LONG WINAPI qaLongW(HWND h,int index,LONG value) {
    static auto fn=(decltype(&SetWindowLongW))GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowLongW");
    if(index==GWL_EXSTYLE && !(GetWindowLongW(h,GWL_STYLE)&WS_CHILD))value=qaExtendedStyle(value);
    return fn(h,index,value);
}
static LONG WINAPI qaLongA(HWND h,int index,LONG value) {
    static auto fn=(decltype(&SetWindowLongA))GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowLongA");
    if(index==GWL_EXSTYLE && !(GetWindowLongW(h,GWL_STYLE)&WS_CHILD))value=qaExtendedStyle(value);
    return fn(h,index,value);
}
static BOOL WINAPI qaShow(HWND h,int show) {
    static auto fn=(decltype(&ShowWindow))GetProcAddress(GetModuleHandleW(L"user32.dll"),"ShowWindow");
    qaStampWindowStyle(h);
    if(!(GetWindowLongW(h,GWL_STYLE)&WS_CHILD)){
        // Minimized tool windows are arranged as visible desktop icons by
        // USER32, which moves them back onscreen even with NOACTIVATE set.
        if(show==SW_MINIMIZE || show==SW_SHOWMINIMIZED || show==SW_SHOWMINNOACTIVE || show==SW_FORCEMINIMIZE)show=SW_HIDE;
        else if(show!=SW_HIDE)show=SW_SHOWNOACTIVATE;
    }
    return fn(h,show);
}
static int WINAPI qaBoxA(HWND,LPCSTR message,LPCSTR title,UINT){
    char path[128];sprintf_s(path,"offline_dev/analysis/qa-dialog-%lu.log",GetCurrentProcessId());FILE* f=nullptr;fopen_s(&f,path,"a");if(f){fprintf(f,"%s: %s\n",title?title:"",message?message:"");fclose(f);}return IDOK;
}
static int WINAPI qaBoxW(HWND,LPCWSTR message,LPCWSTR title,UINT) {
    char body[4096]={},caption[256]={};
    if(message)WideCharToMultiByte(CP_UTF8,0,message,-1,body,sizeof(body),nullptr,nullptr);
    if(title)WideCharToMultiByte(CP_UTF8,0,title,-1,caption,sizeof(caption),nullptr,nullptr);
    return qaBoxA(nullptr,body,caption,0);
}
static BOOL WINAPI qaPosition(HWND h,HWND after,int x,int y,int cx,int cy,UINT flags) {
    static auto original=(decltype(&SetWindowPos))GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowPos");
    qaStampWindowStyle(h);
    if(!(GetWindowLongW(h,GWL_STYLE)&WS_CHILD)){x=-20000;y=-20000;flags&=~SWP_NOMOVE;}
    return original(h,after,x,y,cx,cy,flags|SWP_NOACTIVATE);
}
static BOOL WINAPI qaMove(HWND h,int x,int y,int cx,int cy,BOOL repaint) {
    static auto original=(decltype(&MoveWindow))GetProcAddress(GetModuleHandleW(L"user32.dll"),"MoveWindow");
    if(!(GetWindowLongW(h,GWL_STYLE)&WS_CHILD)){x=-20000;y=-20000;}return original(h,x,y,cx,cy,repaint);
}
static void installQaIsolation() {
    if(qaHookThread!=GetCurrentThreadId()){qaWindowHook=SetWindowsHookExW(WH_CBT,qaWindowCreate,nullptr,GetCurrentThreadId());qaHookThread=GetCurrentThreadId();}
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId());MODULEENTRY32W item={sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(wcsstr(item.szExePath,L"\\Windows\\") || wcsstr(item.szExePath,L"\\WINDOWS\\"))continue;
        BYTE* b=item.modBaseAddr;auto dos=(IMAGE_DOS_HEADER*)b;auto nt=(IMAGE_NT_HEADERS*)(b+dos->e_lfanew);
        auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];if(!dir.VirtualAddress)continue;
        for(auto d=(IMAGE_IMPORT_DESCRIPTOR*)(b+dir.VirtualAddress);d->Name;++d){
            if(!d->OriginalFirstThunk)continue;auto names=(IMAGE_THUNK_DATA*)(b+d->OriginalFirstThunk);auto addresses=(IMAGE_THUNK_DATA*)(b+d->FirstThunk);
            for(;names->u1.AddressOfData;++names,++addresses){if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
                const char* name=(const char*)((IMAGE_IMPORT_BY_NAME*)(b+names->u1.AddressOfData))->Name;void* replacement=nullptr;
                if(!strcmp(name,"SetForegroundWindow"))replacement=(void*)qaForeground;
                else if(!strcmp(name,"SetActiveWindow"))replacement=(void*)qaActive;
                else if(!strcmp(name,"SetFocus"))replacement=(void*)qaFocus;
                else if(!strcmp(name,"BringWindowToTop"))replacement=(void*)qaBringToTop;
                else if(!strcmp(name,"SetCursorPos"))replacement=(void*)qaCursor;
                else if(!strcmp(name,"keybd_event"))replacement=(void*)qaKeyEvent;
                else if(!strcmp(name,"mouse_event"))replacement=(void*)qaMouseEvent;
                else if(!strcmp(name,"SendInput"))replacement=(void*)qaSendInput;
                else if(!strcmp(name,"GetCursorPos"))replacement=(void*)qaGetCursor;
                else if(!strcmp(name,"SetCapture"))replacement=(void*)qaCapture;
                else if(!strcmp(name,"ReleaseCapture"))replacement=(void*)qaReleaseCapture;
                else if(!strcmp(name,"GetCapture"))replacement=(void*)qaGetCapture;
                else if(!strcmp(name,"ClipCursor"))replacement=(void*)qaClip;
                else if(!strcmp(name,"SetWindowPos"))replacement=(void*)qaPosition;
                else if(!strcmp(name,"MoveWindow"))replacement=(void*)qaMove;
                else if(!strcmp(name,"MessageBoxA"))replacement=(void*)qaBoxA;
                else if(!strcmp(name,"MessageBoxW"))replacement=(void*)qaBoxW;
                else if(!strcmp(name,"CreateWindowExW"))replacement=(void*)qaCreateW;
                else if(!strcmp(name,"CreateWindowExA"))replacement=(void*)qaCreateA;
                else if(!strcmp(name,"ShowWindow"))replacement=(void*)qaShow;
                else if(!strcmp(name,"ShowWindowAsync"))replacement=(void*)qaShow;
                else if(!strcmp(name,"SetWindowLongW"))replacement=(void*)qaLongW;
                else if(!strcmp(name,"SetWindowLongA"))replacement=(void*)qaLongA;
                if(replacement){DWORD old;VirtualProtect(&addresses->u1.Function,4,PAGE_READWRITE,&old);addresses->u1.Function=(DWORD)replacement;VirtualProtect(&addresses->u1.Function,4,old,&old);}
            }
        }
    }while(Module32NextW(snapshot,&item));CloseHandle(snapshot);
}
#else
static void installQaIsolation(){}
#endif
