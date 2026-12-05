#pragma once
#include "offline_frontend.h"

namespace reborn {
inline const int displaySizes[][2]={{1024,768},{1280,720},{1280,960},{1600,900},{1920,1080},
    {2560,1440}};
struct DisplaySettings { int width=1024,height=768,maxFps=0,vsync=0; };
inline bool validDisplay(int width,int height) {
    return width>=640 && height>=480 &&
        ((width<=1920 && height<=1080) || (width==2560 && height==1440));
}
inline DisplaySettings loadDisplay() {
    std::wstring path=dataPath()+L"\\display.ini";
    int choice=GetPrivateProfileIntW(L"Display",L"Choice",0,path.c_str());
    if(choice<0 || choice>=_countof(displaySizes))choice=0;
    DisplaySettings value;
    value.width=GetPrivateProfileIntW(L"Display",L"Width",displaySizes[choice][0],path.c_str());
    value.height=GetPrivateProfileIntW(L"Display",L"Height",displaySizes[choice][1],path.c_str());
    value.maxFps=(int)GetPrivateProfileIntW(L"Display",L"MaxFPS",0,path.c_str());
    value.vsync=GetPrivateProfileIntW(L"Display",L"VSync",0,path.c_str())?1:0;
    if(!validDisplay(value.width,value.height))return {};
    return value;
}
inline int displayIndex(const DisplaySettings& value) {
    for(int i=0;i<(int)_countof(displaySizes);++i)
        if(value.width==displaySizes[i][0] && value.height==displaySizes[i][1])return i;
    return (int)_countof(displaySizes);
}
inline bool saveDisplay(const DisplaySettings& value) {
    if(!validDisplay(value.width,value.height))return false;
    CreateDirectoryW(dataPath().c_str(),nullptr);
    return atomicText(dataPath()+L"\\display.ini",L"[Display]\r\nWidth="+std::to_wstring(value.width)+
        L"\r\nHeight="+std::to_wstring(value.height)+L"\r\nChoice="+std::to_wstring(displayIndex(value))+
        L"\r\nMaxFPS="+std::to_wstring(value.maxFps)+L"\r\nVSync="+std::to_wstring(value.vsync?1:0)+L"\r\n");
}
inline INT_PTR CALLBACK displayDialog(HWND dialog,UINT msg,WPARAM wp,LPARAM lp) {
    auto value=(DisplaySettings*)GetWindowLongPtrW(dialog,DWLP_USER);
    if(msg==WM_INITDIALOG) {
        value=(DisplaySettings*)lp;SetWindowLongPtrW(dialog,DWLP_USER,lp);
        SetDlgItemInt(dialog,1001,value->width,FALSE);SetDlgItemInt(dialog,1002,value->height,FALSE);
        SendDlgItemMessageW(dialog,1001,EM_SETLIMITTEXT,4,0);SendDlgItemMessageW(dialog,1002,EM_SETLIMITTEXT,4,0);
        return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(wp)==IDOK) {
        BOOL validWidth=FALSE,validHeight=FALSE;
        int width=GetDlgItemInt(dialog,1001,&validWidth,FALSE),height=GetDlgItemInt(dialog,1002,&validHeight,FALSE);
        if(!validWidth || !validHeight || !validDisplay(width,height)) {
            MessageBoxW(dialog,L"请输入 640 × 480 至 1920 × 1080 的分辨率，或输入 2560 × 1440。",L"Patrix Reborn",MB_OK|MB_ICONINFORMATION);
            return TRUE;
        }
        value->width=width;value->height=height;EndDialog(dialog,IDOK);return TRUE;
    }
    if((msg==WM_COMMAND && LOWORD(wp)==IDCANCEL) || msg==WM_CLOSE) { EndDialog(dialog,IDCANCEL);return TRUE; }
    return FALSE;
}
inline bool chooseDisplay(HINSTANCE instance,HWND owner,DisplaySettings& value) {
    return DialogBoxParamW(instance,MAKEINTRESOURCEW(201),owner,displayDialog,(LPARAM)&value)==IDOK;
}
}
