#include <windows.h>
#include <d3d9.h>
#include <d3d9on12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include "d3d9_capture_qa.h"

int main(int argc,char** argv) {
    if(argc>1){FILE* output=nullptr;if(freopen_s(&output,argv[1],"w",stdout)!=0)return 2;}
    setvbuf(stdout,nullptr,_IONBF,0);
    WNDCLASSW cls={};cls.lpfnWndProc=DefWindowProcW;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"PatrixDx9Probe";
    if(!RegisterClassW(&cls))return 1;
    unsigned successes=0;bool captureChecked=false;
    if(argc>2)qaCaptureD3D9(stdout,nullptr,"private-no-device",[](FILE**){return EIO;});
    for(int backend=0;backend<4;++backend){
    IDirect3D9* api=nullptr;ID3D12Device* warp=nullptr;
    if(backend==0)api=Direct3DCreate9(D3D_SDK_VERSION);
    if(backend==1 || backend==3){IDirect3D9Ex* extended=nullptr;if(SUCCEEDED(Direct3DCreate9Ex(D3D_SDK_VERSION,&extended)))api=extended;}
    if(backend==2){
        IDXGIFactory4* factory=nullptr;IDXGIAdapter* adapter=nullptr;
        HRESULT hr=CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if(SUCCEEDED(hr))hr=factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter));
        if(SUCCEEDED(hr))hr=D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&warp));
        if(SUCCEEDED(hr)){
            auto create=(PFN_Direct3DCreate9On12)GetProcAddress(GetModuleHandleW(L"d3d9.dll"),"Direct3DCreate9On12");
            D3D9ON12_ARGS options={};options.Enable9On12=TRUE;options.pD3D12Device=warp;
            if(create)api=create(D3D_SDK_VERSION,&options,1);
        }
        printf("{\"backend\":2,\"warp_creation_hr\":\"%08lX\",\"api_created\":%s}\n",(DWORD)hr,api?"true":"false");
        if(adapter)adapter->Release();if(factory)factory->Release();
    }
    if(!api){if(warp)warp->Release();continue;}
    for(int position=0;position<2;++position)for(int explicitSize=0;explicitSize<2;++explicitSize){
        int coordinate=position?0:-20000;
        HWND window=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,cls.lpszClassName,L"Patrix DX9 probe",WS_OVERLAPPEDWINDOW,
            coordinate,coordinate,1024,768,nullptr,nullptr,cls.hInstance,nullptr);
        if(!window){api->Release();return 3;}
        D3DPRESENT_PARAMETERS parameters={};parameters.Windowed=TRUE;parameters.SwapEffect=D3DSWAPEFFECT_DISCARD;
        parameters.hDeviceWindow=window;parameters.BackBufferWidth=explicitSize?1024:0;parameters.BackBufferHeight=explicitSize?768:0;
        IDirect3DDevice9* device=nullptr;
        HRESULT hr;
        if(backend==3){IDirect3DDevice9Ex* output=nullptr;hr=((IDirect3D9Ex*)api)->CreateDeviceEx(D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&parameters,nullptr,&output);device=output;}
        else hr=api->CreateDevice(D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&parameters,&device);
        bool pixels=false;
        HRESULT managedTexture=E_FAIL,managedBuffer=E_FAIL;
        if(SUCCEEDED(hr)){
            IDirect3DTexture9* texture=nullptr;IDirect3DVertexBuffer9* buffer=nullptr;
            managedTexture=device->CreateTexture(64,64,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&texture,nullptr);
            managedBuffer=device->CreateVertexBuffer(1024,0,0,D3DPOOL_MANAGED,&buffer,nullptr);
            if(texture)texture->Release();if(buffer)buffer->Release();
            IDirect3DSurface9* back=nullptr;IDirect3DSurface9* copy=nullptr;D3DSURFACE_DESC desc={};D3DLOCKED_RECT locked={};
            if(SUCCEEDED(device->Clear(0,nullptr,D3DCLEAR_TARGET,0xff2581c4,1,0)) && SUCCEEDED(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)) &&
                SUCCEEDED(back->GetDesc(&desc)) && SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,&copy,nullptr)) &&
                SUCCEEDED(device->GetRenderTargetData(back,copy)) && SUCCEEDED(copy->LockRect(&locked,nullptr,D3DLOCK_READONLY))){
                pixels=(*(DWORD*)locked.pBits&0xffffff)==0x2581c4;copy->UnlockRect();
            }
            if(copy)copy->Release();if(back)back->Release();
            if(pixels)++successes;
            if(pixels && !captureChecked && argc>3){
                qaCaptureD3D9(stdout,device,"private-native-readback",[&](FILE** file){return fopen_s(file,argv[2],"wb");});
                qaCaptureD3D9(stdout,device,"private-output-open-failure",[&](FILE** file){return fopen_s(file,argv[3],"wb");});
                captureChecked=true;
            }
            device->Release();
        }
        printf("{\"backend\":%d,\"offscreen\":%s,\"explicit_size\":%s,\"hr\":\"%08lX\",\"pixels_verified\":%s,\"managed_texture_hr\":\"%08lX\",\"managed_buffer_hr\":\"%08lX\"}\n",backend,position?"false":"true",explicitSize?"true":"false",(DWORD)hr,pixels?"true":"false",(DWORD)managedTexture,(DWORD)managedBuffer);
        DestroyWindow(window);
    }
    api->Release();if(warp)warp->Release();
    }
    UnregisterClassW(cls.lpszClassName,cls.hInstance);
    return successes?0:4;
}
