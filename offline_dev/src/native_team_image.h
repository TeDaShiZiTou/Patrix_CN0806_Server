#pragma once
#include <wincodec.h>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"windowscodecs.lib")
static bool specialImageSize(const std::string& bytes,unsigned& width,unsigned& height) {
    const auto* p=(const unsigned char*)bytes.data();size_t n=bytes.size();
    if(n>=24 && !memcmp(p,"\x89PNG\r\n\x1a\n",8) && !memcmp(p+12,"IHDR",4)) {
        width=(unsigned(p[16])<<24)|(unsigned(p[17])<<16)|(unsigned(p[18])<<8)|p[19];height=(unsigned(p[20])<<24)|(unsigned(p[21])<<16)|(unsigned(p[22])<<8)|p[23];return width && height;
    }
    if(n>=4 && p[0]==255 && p[1]==216)for(size_t i=2;i+4<n;) {
        if(p[i++]!=255)continue;unsigned marker=p[i++];if(marker==216 || marker==1)continue;if(marker==217 || marker==218)break;
        size_t len=(size_t(p[i])<<8)|p[i+1];if(len<2 || len>n-i)return false;
        if((marker>=192 && marker<=195) || (marker>=197 && marker<=199) || (marker>=201 && marker<=203) || (marker>=205 && marker<=207)) {
            if(len<7)return false;height=(unsigned(p[i+3])<<8)|p[i+4];width=(unsigned(p[i+5])<<8)|p[i+6];return width && height;
        }i+=len;
    }return false;
}
static bool specialValidImage(const std::string& bytes) {
    unsigned w=0,h=0;if(bytes.empty() || bytes.size()>4096 || !specialImageSize(bytes,w,h) || w>32 || h>32)return false;
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    IWICImagingFactory* factory=nullptr;IWICStream* stream=nullptr;IWICBitmapDecoder* decoder=nullptr;IWICBitmapFrameDecode* frame=nullptr;IWICFormatConverter* converter=nullptr;
    bool ok=false;
    if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) &&
       SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromMemory((BYTE*)bytes.data(),(DWORD)bytes.size())) &&
       SUCCEEDED(factory->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) &&
       SUCCEEDED(decoder->GetFrame(0,&frame)) && SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
       SUCCEEDED(converter->Initialize(frame,GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) {
        UINT actualW=0,actualH=0;BYTE pixels[32*32*4]={};
        ok=SUCCEEDED(frame->GetSize(&actualW,&actualH)) && actualW==w && actualH==h && SUCCEEDED(converter->CopyPixels(nullptr,w*4,sizeof(pixels),pixels));
    }
    if(converter)converter->Release();if(frame)frame->Release();if(decoder)decoder->Release();if(stream)stream->Release();if(factory)factory->Release();if(SUCCEEDED(init))CoUninitialize();return ok;
}
