#pragma once
#include <vector>
// CDXStatic uses D3DXFont's 12px multiline advance, omitting this font's 2px
// external leading. Only the actual achievement-description font element is
// intercepted; each retained line still uses the retail DrawTextW/color path.
struct NativeAchievementLayoutLine {std::wstring text;int y=0,width=0;};
struct NativeAchievementLayout {
    std::wstring text;BYTE* font=nullptr;RECT rect={};
    std::vector<NativeAchievementLayoutLine> lines;
    int pitch=0,ink=0,bottom=0,limit=0;bool valid=false;
};
static NativeAchievementLayout achievementLayout;
using NativePanelDrawText=LONG (__thiscall*)(void*,void*,const wchar_t*,void*,RECT*,bool,int);
static NativePanelDrawText achievementRetailDraw;
static int achievementTextWidth(void* font,const wchar_t* text,int count) {
    RECT rect={0,0,16384,512};auto draw=(int (WINAPI*)(void*,void*,const wchar_t*,int,RECT*,DWORD,DWORD))(*(void***)font)[15];
    return draw(font,nullptr,text,count,&rect,DT_CALCRECT|DT_SINGLELINE,0xffffffff)>0?rect.right-rect.left:-1;
}
#include "native_mail_detail_layout.h"
static void buildAchievementLayout(BYTE* control,BYTE* font,const wchar_t* text,const RECT& source,BYTE* progress) {
    auto& out=achievementLayout;out={};out.text=text;out.font=font;out.rect=source;
    void* dxfont=field<void*>(font,12);TEXTMETRICW metrics={};
    auto getMetrics=(BOOL (WINAPI*)(void*,TEXTMETRICW*))(*(void***)dxfont)[7];
    if(!getMetrics(dxfont,&metrics) || metrics.tmHeight<=0 || metrics.tmHeight>40)return;
    out.ink=metrics.tmHeight;out.pitch=metrics.tmHeight+(metrics.tmExternalLeading>2?metrics.tmExternalLeading:2);
    // Four pixels of the existing header/body gutter are reassigned to the
    // body. The completion label's original position and text remain intact.
    out.rect.top-=4;out.limit=source.bottom+9;
    if(progress){RECT p=field<RECT>(progress,28);int firstInk=p.top+(p.bottom-p.top-out.ink)/2;out.limit=firstInk-2;}
    int width=source.right-source.left,y=out.rect.top;
    if(width<=0)return;
    std::wstring paragraph;
    auto flush=[&]() {
        if(paragraph.empty()){y+=2;return true;}
        size_t pos=0;
        while(pos<paragraph.size()) {
            size_t low=1,high=paragraph.size()-pos,fit=0;
            while(low<=high){size_t middle=low+(high-low)/2;int pixels=achievementTextWidth(dxfont,paragraph.c_str()+pos,(int)middle);
                if(pixels<0)return false;if(pixels<=width){fit=middle;low=middle+1;}else high=middle-1;}
            if(!fit)return false;
            // Keep a Latin word together when a preceding space is available.
            auto latin=[](wchar_t ch){return (ch>=L'0' && ch<=L'9') || (ch>=L'A' && ch<=L'Z') || (ch>=L'a' && ch<=L'z');};
            if(pos+fit<paragraph.size() && latin(paragraph[pos+fit-1]) && latin(paragraph[pos+fit])) {
                size_t space=paragraph.rfind(L' ',pos+fit-1);if(space!=std::wstring::npos && space>pos)fit=space-pos;
            }
            std::wstring line=paragraph.substr(pos,fit);int pixels=achievementTextWidth(dxfont,line.c_str(),(int)line.size());
            if(pixels<0 || pixels>width)return false;
            out.lines.push_back({line,y,pixels});y+=out.pitch;pos+=fit;
            if(pos<paragraph.size())while(pos<paragraph.size() && paragraph[pos]==L' ')++pos;
        }
        paragraph.clear();return true;
    };
    for(const wchar_t* p=text;*p;++p){if(*p==L'\r')continue;if(*p==L'\n'){if(!flush())return;}else paragraph+=*p;}
    if(!paragraph.empty() && !flush())return;
    out.bottom=out.lines.empty()?out.rect.top:out.lines.back().y+out.ink;
    out.valid=!out.lines.empty() && out.bottom<=out.limit;
    if(logFile){fprintf(logFile,"ACHLAYOUT built lines=%u pitch=%d ink=%d bottom=%d limit=%d valid=%d\n",(unsigned)out.lines.size(),out.pitch,out.ink,out.bottom,out.limit,out.valid?1:0);fflush(logFile);}
    (void)control;
}
static LONG __fastcall achievementDescriptionDraw(BYTE* panel,void*,BYTE* renderer,const wchar_t* text,BYTE* element,RECT* rect,bool shadow,int count) {
    LONG mailResult=0;if(drawNativeMailDetailLabel(panel,renderer,text,element,rect,shadow,count,mailResult))return mailResult;
    BYTE* app=field<BYTE*>(va(0x53966c),0),*control=app?field<BYTE*>(app+8344,20):nullptr;
    if(!text || !rect || !control || field<DWORD>(control,8)!=6 || field<BYTE*>(control,64)!=panel ||
       !field<BYTE*>(control,72) || field<BYTE*>(field<BYTE*>(control,72),0)!=element || count!=-1)
        return achievementRetailDraw(panel,renderer,text,element,rect,shadow,count);
    auto getFont=(BYTE* (__thiscall*)(void*,int))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetFont@CDXPanel@RMDXF@@QAEPAUDXFontNode@2@H@Z");
    BYTE* font=getFont?getFont(panel,field<int>(element,0)):nullptr;
    if(!font || !field<void*>(font,12))return achievementRetailDraw(panel,renderer,text,element,rect,shadow,count);
    auto& layout=achievementLayout;
    if(layout.text!=text || layout.font!=font || memcmp(&layout.rect,rect,sizeof(RECT))!=0) {
        buildAchievementLayout(control,font,text,*rect,field<BYTE*>(app+8344,24));
        // Cache the input rectangle independently of the adjusted draw origin.
        layout.rect=*rect;
    }
    if(!layout.valid)return achievementRetailDraw(panel,renderer,text,element,rect,shadow,count);
    alignas(4) BYTE originalFont[48];memcpy(originalFont,element,sizeof(originalFont));
    field<DWORD>(originalFont,4)=(field<DWORD>(element,4)&~(DT_WORDBREAK|DT_CENTER|DT_RIGHT|DT_VCENTER|DT_BOTTOM))|DT_SINGLELINE;
    for(const auto& line:layout.lines){RECT row=*rect;row.top=line.y;row.bottom=line.y+layout.pitch;
        LONG result=achievementRetailDraw(panel,renderer,line.text.c_str(),originalFont,&row,shadow,(int)line.text.size());if(result<0)return result;}
    return 0;
}
static bool installAchievementDescriptionLayout() {
#ifdef REBORN_PAGE_QA
    char baseline[2];if(GetEnvironmentVariableA("REBORN_PAGE_QA_LAYOUT_BASELINE",baseline,sizeof(baseline)))return false;
#endif
    BYTE* gui=(BYTE*)GetModuleHandleW(L"RMGUI.dll");if(!gui)return false;
    BYTE* call=gui+0x3d69c;const BYTE expected[]={0xe8,0x2f,0x0f,0xff,0xff};
    if(memcmp(call,expected,sizeof(expected)))return false;
    achievementRetailDraw=(NativePanelDrawText)(gui+0x2e5d0);
    BYTE replacement[5]={0xe8};field<DWORD>(replacement,1)=(DWORD)((BYTE*)achievementDescriptionDraw-(call+5));DWORD old=0;
    if(!VirtualProtect(call,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old))return false;
    memcpy(call,replacement,sizeof(replacement));VirtualProtect(call,sizeof(replacement),old,&old);FlushInstructionCache(GetCurrentProcess(),call,sizeof(replacement));return true;
}
