#pragma once
struct NativeMailDetailLayout {
    std::wstring text,display;BYTE* font=nullptr;RECT rect={};int width=0,pixels=0;bool valid=false;
};
static NativeMailDetailLayout nativeMailDetailLayouts[2];
static bool drawNativeMailDetailLabel(BYTE* panel,BYTE* renderer,const wchar_t* text,BYTE* element,RECT* rect,bool shadow,int count,LONG& result) {
    BYTE* app=field<BYTE*>(va(0x53966c),0);if(!app || !text || !element || !rect || count!=-1)return false;
    for(unsigned index=0;index<2;++index){
        BYTE* control=field<BYTE*>(app+9640,80+4*index);
        if(!control || field<DWORD>(control,8)!=6 || field<BYTE*>(control,64)!=panel || !field<BYTE*>(control,72) ||
           field<BYTE*>(field<BYTE*>(control,72),0)!=element)continue;
        auto getFont=(BYTE* (__thiscall*)(void*,int))GetProcAddress(GetModuleHandleW(L"RMGUI.dll"),"?GetFont@CDXPanel@RMDXF@@QAEPAUDXFontNode@2@H@Z");
        BYTE* font=getFont?getFont(panel,field<int>(element,0)):nullptr;
        if(!font || !field<void*>(font,12))return false;
        auto& layout=nativeMailDetailLayouts[index];
        if(layout.text!=text || layout.font!=font || memcmp(&layout.rect,rect,sizeof(RECT))){
            layout={};layout.text=text;layout.font=font;layout.rect=*rect;layout.width=rect->right-rect->left;
            if(layout.width<=0)return false;void* dxfont=field<void*>(font,12);
            int full=achievementTextWidth(dxfont,text,(int)layout.text.size());if(full<0)return false;
            layout.display=layout.text;layout.pixels=full;
            if(full>layout.width){
                size_t low=0,high=layout.text.size(),fit=0;
                while(low<=high){size_t middle=low+(high-low)/2;std::wstring candidate=layout.text.substr(0,middle)+L"...";
                    int pixels=achievementTextWidth(dxfont,candidate.c_str(),(int)candidate.size());if(pixels<0)return false;
                    if(pixels<=layout.width){fit=middle;low=middle+1;}else {if(!middle)break;high=middle-1;}}
                // Do not split a UTF-16 surrogate pair at the display boundary.
                if(fit && fit<layout.text.size() && layout.text[fit-1]>=0xd800 && layout.text[fit-1]<=0xdbff && layout.text[fit]>=0xdc00 && layout.text[fit]<=0xdfff)--fit;
                layout.display=layout.text.substr(0,fit)+L"...";
                layout.pixels=achievementTextWidth(dxfont,layout.display.c_str(),(int)layout.display.size());
            }
            layout.valid=layout.pixels>=0 && layout.pixels<=layout.width;
        }
        if(!layout.valid)return false;
        // Retain the complete control value and the retail font/color path.
        // The old D3DX renderer does not support DT_END_ELLIPSIS reliably.
        result=achievementRetailDraw(panel,renderer,layout.display.c_str(),element,rect,shadow,(int)layout.display.size());
        return true;
    }
    return false;
}
