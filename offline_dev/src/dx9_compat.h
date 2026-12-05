#pragma once
#include <d3d9.h>
#include "loading_art.h"
#include "scope_mask_fix.h"
#ifdef REBORN_MOVEMENT_QA
#include "d3d9_capture_qa.h"
inline static bool qaMovementInBattle=false;
static HRESULT (WINAPI* qaMovementPresentOriginal)(IDirect3DDevice9*,const RECT*,const RECT*,HWND,const RGNDATA*);
static void** qaMovementPresentSlot=nullptr;
static HRESULT WINAPI qaMovementPresent(IDirect3DDevice9* device,const RECT* src,const RECT* dst,HWND window,const RGNDATA* dirty) {
    static DWORD firstPresent=GetTickCount();
    static DWORD battlePresent=0;
    static bool enabled=GetEnvironmentVariableA("REBORN_QA_MOTION_CAPTURE",nullptr,0)!=0;
    static bool loadingCaptured=false,battleCaptured=false;
    if(qaMovementInBattle && !battlePresent)battlePresent=GetTickCount();
    bool& captured=qaMovementInBattle?battleCaptured:loadingCaptured;
    const bool due=qaMovementInBattle?(GetTickCount()-battlePresent>4000):(GetTickCount()-firstPresent>400);
    if(enabled && !captured && due){
        const char* path=qaMovementInBattle?"offline_dev/analysis/movement-native.bmp":"offline_dev/analysis/loading-native.bmp";
        captured=qaCaptureD3D9(nullptr,device,qaMovementInBattle?"movement":"loading",[&](FILE** file){return fopen_s(file,path,"wb");});
    }
    return qaMovementPresentOriginal?qaMovementPresentOriginal(device,src,dst,window,dirty):D3DERR_INVALIDCALL;
}
static void qaMovementHookPresent(IDirect3DDevice9* device){
    if(!device)return;
    void** table=*(void***)device;
    if(!table)return;
    DWORD old=0;
    if(table[17]!=(void*)qaMovementPresent && VirtualProtect(table+17,sizeof(void*),PAGE_READWRITE,&old)){
        qaMovementPresentOriginal=(decltype(qaMovementPresentOriginal))table[17];
        table[17]=(void*)qaMovementPresent;
        qaMovementPresentSlot=table+17;
        VirtualProtect(table+17,sizeof(void*),old,&old);
    }
}
#endif

// Scope diagnostics and fallback to this client's RMDXLib import only.
inline FILE* dx9Log = nullptr;
#if defined(REBORN_PAGE_QA) || defined(REBORN_GUNPLAY_QA) || defined(REBORN_LOCAL_PVP_QA)
inline IDirect3DDevice9* qaCaptureDevice = nullptr;
#endif
inline IDirect3D9* (WINAPI* retailCreate9)(UINT) = nullptr;
inline HRESULT (WINAPI* retailCreateDevice)(IDirect3D9*,UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS*,IDirect3DDevice9**) = nullptr;
inline HRESULT (WINAPI* retailReset)(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*) = nullptr;
inline DWORD* dx9IatSlot=nullptr;
inline void** dx9CreateDeviceSlot=nullptr;
inline void** dx9ResetSlot=nullptr;

static bool dx9IsCommittedReadable(const void* address,size_t bytes) {
    if(!address || !bytes)return false;
    MEMORY_BASIC_INFORMATION mbi={};
    if(!VirtualQuery(address,&mbi,sizeof(mbi)))return false;
    if(mbi.State!=MEM_COMMIT)return false;
    const DWORD protect=mbi.Protect;
    if(protect&(PAGE_NOACCESS|PAGE_GUARD))return false;
    const DWORD readable=PAGE_READONLY|PAGE_READWRITE|PAGE_WRITECOPY|
        PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY;
    if((protect&readable)==0)return false;
    const BYTE* base=(const BYTE*)mbi.BaseAddress;
    const BYTE* ptr=(const BYTE*)address;
    return ptr>=base && (size_t)((base+mbi.RegionSize)-ptr)>=bytes;
}
static bool dx9RestoreVtableSlot(void**& slot,void* expectedHook,void* original) {
    void** target=slot;
    slot=nullptr;
    if(!target || !original || !dx9IsCommittedReadable(target,sizeof(void*)))return false;
    if(*target!=expectedHook)return false;
    DWORD old=0;
    if(!VirtualProtect(target,sizeof(void*),PAGE_READWRITE,&old))return false;
    *target=original;
    VirtualProtect(target,sizeof(void*),old,&old);
    return true;
}
static bool dx9RestoreIatSlot(DWORD*& slot,DWORD expectedHook,DWORD original) {
    DWORD* target=slot;
    slot=nullptr;
    if(!target || !original || !dx9IsCommittedReadable(target,sizeof(DWORD)))return false;
    if(*target!=expectedHook)return false;
    DWORD old=0;
    if(!VirtualProtect(target,sizeof(DWORD),PAGE_READWRITE,&old))return false;
    *target=original;
    VirtualProtect(target,sizeof(DWORD),old,&old);
    return true;
}
static HRESULT WINAPI compatibleReset(IDirect3DDevice9* device,D3DPRESENT_PARAMETERS* parameters) {
    if(!retailReset)return D3DERR_INVALIDCALL;
    reborn::LoadingArtwork::onBeforeReset(device);
    HRESULT hr=retailReset(device,parameters);
    reborn::LoadingArtwork::onAfterReset(device,hr);
    return hr;
}
static void hookDeviceReset(IDirect3DDevice9* device) {
    if(!device)return;
    void** table=*(void***)device;
    if(!table)return;
    DWORD old=0;
    if(table[16]!=(void*)compatibleReset && VirtualProtect(table+16,sizeof(void*),PAGE_READWRITE,&old)) {
        retailReset=(decltype(retailReset))table[16];
        table[16]=(void*)compatibleReset;
        dx9ResetSlot=table+16;
        VirtualProtect(table+16,sizeof(void*),old,&old);
    }
}
static HRESULT WINAPI compatibleDevice(IDirect3D9* api,UINT adapter,D3DDEVTYPE type,HWND focus,DWORD flags,D3DPRESENT_PARAMETERS* parameters,IDirect3DDevice9** device) {
#ifdef REBORN_LOCAL_PVP_QA
    char forced[2];if(GetEnvironmentVariableA("REBORN_QA_DEVICE_FAILURE",forced,sizeof(forced))) {
        if(device)*device=nullptr;
        if(dx9Log){fprintf(dx9Log,"D3D9 QA forced device failure\n");fflush(dx9Log);}
        return D3DERR_NOTAVAILABLE;
    }
#endif
    if(!api || !parameters || !device || !retailCreateDevice)return D3DERR_INVALIDCALL;
    D3DPRESENT_PARAMETERS requested=*parameters;
    // The engine needs D3DPOOL_MANAGED resources. An Ex device can initialize
    // successfully and then reject those resources, crashing the native loader.
    HRESULT result=retailCreateDevice(api,adapter,type,focus,flags,parameters,device);
    if(SUCCEEDED(result) && *device){hookDeviceReset(*device);reborn::LoadingArtwork::attach(*device);reborn::ScopeMaskFix::attach(*device);}
#ifdef REBORN_MOVEMENT_QA
    if(SUCCEEDED(result) && *device)qaMovementHookPresent(*device);
#endif
#if defined(REBORN_PAGE_QA) || defined(REBORN_GUNPLAY_QA) || defined(REBORN_LOCAL_PVP_QA)
    if(SUCCEEDED(result) && *device)qaCaptureDevice=*device;
#endif
    if(dx9Log){fprintf(dx9Log,"D3D9 CreateDevice adapter=%u windowed=%d size=%ux%u interval=%08lX swap=%u flags=%08lX hr=%08lX\n",adapter,requested.Windowed,requested.BackBufferWidth,requested.BackBufferHeight,requested.PresentationInterval,(unsigned)requested.SwapEffect,flags,(DWORD)result);fflush(dx9Log);}
    if(SUCCEEDED(result) || !requested.Windowed)return result;
    for(UINT next=0;next<api->GetAdapterCount();++next) {
        D3DDISPLAYMODE mode={};if(FAILED(api->GetAdapterDisplayMode(next,&mode)))continue;
        for(int software=0;software<2;++software) {
            if(next==adapter && !software)continue;
            D3DPRESENT_PARAMETERS attempt=requested;attempt.BackBufferFormat=mode.Format;
            DWORD behavior=software?((flags&~(D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_MIXED_VERTEXPROCESSING|D3DCREATE_PUREDEVICE))|D3DCREATE_SOFTWARE_VERTEXPROCESSING):flags;
            result=retailCreateDevice(api,next,type,focus,behavior,&attempt,device);
            if(dx9Log){D3DADAPTER_IDENTIFIER9 id={};api->GetAdapterIdentifier(next,0,&id);fprintf(dx9Log,"D3D9 fallback adapter=%u name=%s softwareVP=%d hr=%08lX\n",next,id.Description,software,(DWORD)result);fflush(dx9Log);}
            if(SUCCEEDED(result) && *device){
                hookDeviceReset(*device);
                reborn::LoadingArtwork::attach(*device);
                reborn::ScopeMaskFix::attach(*device);
#ifdef REBORN_MOVEMENT_QA
                qaMovementHookPresent(*device);
#endif
#if defined(REBORN_PAGE_QA) || defined(REBORN_GUNPLAY_QA) || defined(REBORN_LOCAL_PVP_QA)
                qaCaptureDevice=*device;
#endif
                *parameters=attempt;return result;}
        }
    }
    return result;
}
static IDirect3D9* WINAPI compatibleCreate9(UINT sdk) {
    if(!retailCreate9)return nullptr;
    IDirect3D9* api=retailCreate9(sdk);if(!api)return nullptr;
    auto table=*(void***)api;
    if(!table)return api;
    DWORD old=0;
    if(table[16]!=(void*)compatibleDevice && VirtualProtect(table+16,sizeof(void*),PAGE_READWRITE,&old)) {
        retailCreateDevice=(decltype(retailCreateDevice))table[16];
        table[16]=(void*)compatibleDevice;
        dx9CreateDeviceSlot=table+16;
        VirtualProtect(table+16,sizeof(void*),old,&old);
    }
    return api;
}
static void hookExistingDx9DeviceFactory() {
    if(!retailCreate9)return;
    IDirect3D9* api=compatibleCreate9(D3D_SDK_VERSION);if(api)api->Release();
}
inline void clearDx9CompatibilityLog() {
    dx9Log=nullptr;
}
inline void uninstallDx9Compatibility() {
    const bool hadReset=dx9ResetSlot!=nullptr;
    if(dx9RestoreVtableSlot(dx9ResetSlot,(void*)compatibleReset,(void*)retailReset) || !hadReset) {
        retailReset=nullptr;
    }
#ifdef REBORN_MOVEMENT_QA
    const bool hadPresent=qaMovementPresentSlot!=nullptr;
    if(dx9RestoreVtableSlot(qaMovementPresentSlot,(void*)qaMovementPresent,(void*)qaMovementPresentOriginal) || !hadPresent) {
        qaMovementPresentOriginal=nullptr;
    }
#endif
    const bool hadCreateDevice=dx9CreateDeviceSlot!=nullptr;
    if(dx9RestoreVtableSlot(dx9CreateDeviceSlot,(void*)compatibleDevice,(void*)retailCreateDevice) || !hadCreateDevice) {
        retailCreateDevice=nullptr;
    }
    const bool hadIat=dx9IatSlot!=nullptr;
    if(dx9RestoreIatSlot(dx9IatSlot,(DWORD)compatibleCreate9,(DWORD)retailCreate9) || !hadIat) {
        retailCreate9=nullptr;
    }
#if defined(REBORN_PAGE_QA) || defined(REBORN_GUNPLAY_QA) || defined(REBORN_LOCAL_PVP_QA)
    qaCaptureDevice=nullptr;
#endif
    dx9Log=nullptr;
}
struct Dx9CompatibilityGuard {
    ~Dx9CompatibilityGuard() { uninstallDx9Compatibility(); }
};
inline void installDx9Compatibility(FILE* output,bool load=false) {
    BYTE* base=(BYTE*)GetModuleHandleW(L"RMDXLib.dll");if(!base && load)base=(BYTE*)LoadLibraryW(L"RMDXLib.dll");if(!base)return;dx9Log=output;
#ifdef REBORN_GUNPLAY_QA
    if(output){fprintf(output,"D3D9 factory inspect base=%p load=%d\n",base,load);fflush(output);}
#endif
#if defined(REBORN_PAGE_QA) || defined(REBORN_GUNPLAY_QA)
    static bool reportedExtendedRequest=false;
    if(!reportedExtendedRequest && GetEnvironmentVariableA("REBORN_QA_D3D9EX",nullptr,0)) {
        reportedExtendedRequest=true;
        if(dx9Log){fprintf(dx9Log,"D3D9 QA Ex request ignored: native managed resources require ordinary D3D9\n");fflush(dx9Log);}
    }
#endif
    auto nt=(IMAGE_NT_HEADERS*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
    auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];if(!dir.VirtualAddress)return;
    for(auto entry=(IMAGE_IMPORT_DESCRIPTOR*)(base+dir.VirtualAddress);entry->Name;++entry) {
        if(!entry->OriginalFirstThunk)continue;
        auto names=(IMAGE_THUNK_DATA*)(base+entry->OriginalFirstThunk),addresses=(IMAGE_THUNK_DATA*)(base+entry->FirstThunk);
        for(;names->u1.AddressOfData;++names,++addresses) {
            if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
            auto name=(IMAGE_IMPORT_BY_NAME*)(base+names->u1.AddressOfData);
            if(strcmp((const char*)name->Name,"Direct3DCreate9"))continue;
#ifdef REBORN_GUNPLAY_QA
            if(output){fprintf(output,"D3D9 factory import slot=%p original=%p wrapper=%p\n",&addresses->u1.Function,(void*)addresses->u1.Function,compatibleCreate9);fflush(output);}
#endif
            if(addresses->u1.Function==(DWORD)compatibleCreate9){dx9IatSlot=&addresses->u1.Function;if(load)hookExistingDx9DeviceFactory();return;}
            DWORD old;if(!VirtualProtect(&addresses->u1.Function,sizeof(DWORD),PAGE_READWRITE,&old))return;
            retailCreate9=(decltype(retailCreate9))addresses->u1.Function;
            addresses->u1.Function=(DWORD)compatibleCreate9;
            dx9IatSlot=&addresses->u1.Function;
            VirtualProtect(&addresses->u1.Function,sizeof(DWORD),old,&old);if(load)hookExistingDx9DeviceFactory();return;
        }
    }
}
