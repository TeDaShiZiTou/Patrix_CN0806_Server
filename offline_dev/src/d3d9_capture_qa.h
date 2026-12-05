#pragma once
#include <d3d9.h>
#include <stdio.h>
#include <stdint.h>
#include <errno.h>

// Keep native rendering checks independent from the optional BMP evidence.
// The caller still decides whether a failed capture invalidates its scenario.
template<class OpenCaptureFile>
static bool qaCaptureD3D9(FILE* log,IDirect3DDevice9* device,const char* label,OpenCaptureFile openFile) {
    IDirect3DSurface9* back=nullptr;IDirect3DSurface9* copy=nullptr;D3DSURFACE_DESC desc={};D3DLOCKED_RECT pixels={};
    bool locked=false,ok=false;const char* phase="device";HRESULT hr=E_POINTER;int status=0;UINT row=0;
    if(device) {
        phase="GetBackBuffer";hr=device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back);
        if(SUCCEEDED(hr) && !back)hr=E_POINTER;
        if(SUCCEEDED(hr)) {
            phase="GetDesc";hr=back->GetDesc(&desc);
            if(SUCCEEDED(hr) && !desc.Width)hr=E_INVALIDARG;
            if(SUCCEEDED(hr)) {
                phase="format";hr=(desc.Width && desc.Height && (desc.Format==D3DFMT_X8R8G8B8 || desc.Format==D3DFMT_A8R8G8B8))?S_OK:D3DERR_NOTAVAILABLE;
                if(SUCCEEDED(hr)) {
                    phase="CreateOffscreenPlainSurface";hr=device->CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,&copy,nullptr);
                    if(SUCCEEDED(hr) && !copy)hr=E_POINTER;
                    if(SUCCEEDED(hr)) {
                        phase="GetRenderTargetData";hr=device->GetRenderTargetData(back,copy);
                        if(SUCCEEDED(hr)) {
                            phase="LockRect";hr=copy->LockRect(&pixels,nullptr,D3DLOCK_READONLY);locked=SUCCEEDED(hr);
                            if(locked) {
                                const uint64_t imageBytes=(uint64_t)desc.Width*desc.Height*4;
                                phase="bitmap_size";hr=imageBytes<=UINT32_MAX-(sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER))?S_OK:E_INVALIDARG;
                                if(SUCCEEDED(hr)) {
                                    FILE* file=nullptr;phase="open";status=openFile(&file);hr=S_OK;
                                    if(status==0 && file) {
                                        BITMAPFILEHEADER header={};BITMAPINFOHEADER info={};header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(info);header.bfSize=(DWORD)(header.bfOffBits+imageBytes);
                                        info.biSize=sizeof(info);info.biWidth=(LONG)desc.Width;info.biHeight=-(LONG)desc.Height;info.biPlanes=1;info.biBitCount=32;info.biSizeImage=(DWORD)imageBytes;
                                        phase="write_header";if(fwrite(&header,sizeof(header),1,file)!=1 || fwrite(&info,sizeof(info),1,file)!=1)status=ferror(file)?errno:1;
                                        if(status==0)for(row=0;row<desc.Height;++row) {
                                            phase="write_pixels";if(fwrite((BYTE*)pixels.pBits+(size_t)row*pixels.Pitch,(size_t)desc.Width*4,1,file)!=1){status=ferror(file)?errno:1;break;}
                                        }
                                        if(status==0)phase="close";if(fclose(file)!=0 && status==0)status=errno?errno:1;
                                        ok=status==0;
                                    } else if(status==0)status=EIO;
                                }
                                HRESULT unlockHr=copy->UnlockRect();locked=false;
                                if(FAILED(unlockHr) && ok){phase="UnlockRect";hr=unlockHr;ok=false;}
                            }
                        }
                    }
                }
            }
        }
    }
    if(locked)copy->UnlockRect();if(copy)copy->Release();if(back)back->Release();
    if(log){fprintf(log,"D3D9_CAPTURE result=%s label=%s phase=%s hr=%08lX status=%d format=%u width=%u height=%u row=%u\n",ok?"ok":"fail",label?label:"",phase,(DWORD)hr,status,(unsigned)desc.Format,desc.Width,desc.Height,row);fflush(log);}
    return ok;
}
static void qaLogD3D9CaptureSkip(FILE* log,const char* label,const char* phase,int status) {
    if(log){fprintf(log,"D3D9_CAPTURE result=fail label=%s phase=%s hr=00000000 status=%d format=0 width=0 height=0 row=0\n",label?label:"",phase?phase:"configuration",status);fflush(log);}
}
