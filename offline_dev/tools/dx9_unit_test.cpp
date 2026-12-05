#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "dx9_compat.h"

// Exercise the production hook teardown against disposable Win32 pages. No
// retail modules, D3D device, account files or native game process are loaded.
static unsigned checks=0;
static void check(bool ok,const char* name) {
    ++checks;
    if (!ok) { fprintf(stderr,"FAIL %s\n",name); ExitProcess(1); }
}
// Distinct observable bodies prevent link-time identical COMDAT folding from
// turning the original, installed and foreign-hook controls into one address.
static volatile unsigned hookActivity=0;
static void originalHook() { hookActivity=1; }
static void installedHook() { hookActivity=2; }
static void otherHook() { hookActivity=3; }
static unsigned resetCalls=0;
static HRESULT resetResult=S_OK;
static HRESULT WINAPI resetStub(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*) {
    ++resetCalls; return resetResult;
}
static IDirect3D9* WINAPI createStub(UINT) { return nullptr; }
static HRESULT WINAPI deviceStub(IDirect3D9*,UINT,D3DDEVTYPE,HWND,DWORD,
                                D3DPRESENT_PARAMETERS*,IDirect3DDevice9**) {
    return E_FAIL;
}
static DWORD protection(const void* address) {
    MEMORY_BASIC_INFORMATION info={};
    check(VirtualQuery(address,&info,sizeof(info))==sizeof(info),"query disposable page");
    return info.Protect;
}
int main() {
    static_assert(sizeof(void*)==sizeof(DWORD),"Retail Patrix is x86");
    SYSTEM_INFO info={}; GetSystemInfo(&info);
    const size_t size=info.dwPageSize;
    BYTE* page=(BYTE*)VirtualAlloc(nullptr,size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    BYTE* reserved=(BYTE*)VirtualAlloc(nullptr,size,MEM_RESERVE,PAGE_NOACCESS);
    check(page && reserved,"allocate owned pages");
    check(!dx9IsCommittedReadable(nullptr,4),"null address rejected");
    check(!dx9IsCommittedReadable(page,0),"empty range rejected");
    check(!dx9IsCommittedReadable(reserved,4),"uncommitted slot rejected");
    check(dx9IsCommittedReadable(page,size),"complete committed range accepted");
    check(dx9IsCommittedReadable(page+size-4,4),"last pointer in range accepted");
    check(!dx9IsCommittedReadable(page+size-4,5),"range crossing region rejected");

    void** cell=(void**)page;
    *cell=(void*)installedHook;
    void** slot=cell;
    DWORD old=0;
    check(VirtualProtect(page,size,PAGE_READONLY,&old)!=0,"protect table as read only");
    check(dx9RestoreVtableSlot(slot,(void*)installedHook,(void*)originalHook),"restore matching vtable hook");
    check(slot==nullptr && *cell==(void*)originalHook,"restore clears tracking and writes original pointer");
    check(protection(page)==PAGE_READONLY,"restore preserves page protection");
    check(!dx9RestoreVtableSlot(slot,(void*)installedHook,(void*)originalHook),"vtable restore is idempotent");
    check(VirtualProtect(page,size,PAGE_READWRITE,&old)!=0,"make table writable");
    *cell=(void*)otherHook; slot=cell;
    check(!dx9RestoreVtableSlot(slot,(void*)installedHook,(void*)originalHook),"foreign replacement is not overwritten");
    check(slot==nullptr && *cell==(void*)otherHook,"foreign pointer survives teardown");
    slot=cell;
    check(!dx9RestoreVtableSlot(slot,(void*)otherHook,nullptr),"missing original rejected");
    check(slot==nullptr && *cell==(void*)otherHook,"missing original leaves table intact");
    slot=(void**)reserved;
    check(!dx9RestoreVtableSlot(slot,(void*)installedHook,(void*)originalHook),"unmapped vtable is not dereferenced");
    check(slot==nullptr,"unmapped tracking cleared");

    DWORD* import=(DWORD*)(page+32);
    *import=(DWORD)installedHook;
    DWORD* iat=import;
    check(VirtualProtect(page,size,PAGE_READONLY,&old)!=0,"protect import table");
    check(dx9RestoreIatSlot(iat,(DWORD)installedHook,(DWORD)originalHook),"restore matching IAT hook");
    check(iat==nullptr && *import==(DWORD)originalHook,"IAT original restored");
    check(protection(page)==PAGE_READONLY,"IAT protection preserved");
    check(!dx9RestoreIatSlot(iat,(DWORD)installedHook,(DWORD)originalHook),"IAT restore is idempotent");
    check(VirtualProtect(page,size,PAGE_READWRITE,&old)!=0,"make import writable");
    *import=(DWORD)otherHook; iat=import;
    check(!dx9RestoreIatSlot(iat,(DWORD)installedHook,(DWORD)originalHook),"foreign IAT replacement preserved");
    check(iat==nullptr && *import==(DWORD)otherHook,"foreign import unchanged");
    check(VirtualProtect(page,size,PAGE_NOACCESS,&old)!=0,"make stale table inaccessible");
    slot=cell; iat=import;
    check(!dx9IsCommittedReadable(page,4),"no access page rejected");
    check(!dx9RestoreVtableSlot(slot,(void*)installedHook,(void*)originalHook),"inaccessible vtable skipped");
    check(!dx9RestoreIatSlot(iat,(DWORD)installedHook,(DWORD)originalHook),"inaccessible IAT skipped");
    check(VirtualProtect(page,size,PAGE_READWRITE|PAGE_GUARD,&old)!=0,"guard disposable table");
    check(!dx9IsCommittedReadable(page,4),"guard page rejected without consuming guard");
    check(protection(page)==(PAGE_READWRITE|PAGE_GUARD),"guard remains active");
    check(VirtualProtect(page,size,PAGE_READWRITE,&old)!=0,"remove guard");

    retailReset=nullptr;
    check(compatibleReset(nullptr,nullptr)==D3DERR_INVALIDCALL,"absent Reset fails cleanly");
    retailReset=resetStub;
    resetResult=S_OK;
    check(compatibleReset(nullptr,nullptr)==S_OK && resetCalls==1,"Reset success forwarded once");
    resetResult=D3DERR_DEVICELOST;
    check(compatibleReset(nullptr,nullptr)==D3DERR_DEVICELOST && resetCalls==2,"Reset failure preserved");
    retailCreate9=nullptr;
    check(compatibleCreate9(D3D_SDK_VERSION)==nullptr,"absent factory fails cleanly");
    retailCreateDevice=nullptr;
    check(compatibleDevice(nullptr,0,D3DDEVTYPE_HAL,nullptr,0,nullptr,nullptr)==D3DERR_INVALIDCALL,
          "absent device arguments fail cleanly");

    void** reset=(void**)(page+64);
    void** factory=(void**)(page+72);
    *reset=(void*)compatibleReset; *factory=(void*)compatibleDevice;
    *import=(DWORD)compatibleCreate9;
    dx9ResetSlot=reset; dx9CreateDeviceSlot=factory; dx9IatSlot=import;
    retailReset=resetStub; retailCreateDevice=deviceStub; retailCreate9=createStub;
    { Dx9CompatibilityGuard guard; }
    check(*reset==(void*)resetStub && *factory==(void*)deviceStub && *import==(DWORD)createStub,
          "RAII restores all owned hook sites");
    check(!dx9ResetSlot && !dx9CreateDeviceSlot && !dx9IatSlot,"RAII clears all tracked sites");
    check(!retailReset && !retailCreateDevice && !retailCreate9 && !dx9Log,"RAII clears callbacks and log");
    uninstallDx9Compatibility();
    check(!retailReset && !retailCreateDevice && !retailCreate9,"second uninstall remains clean");

    *reset=(void*)otherHook; dx9ResetSlot=reset; retailReset=resetStub;
    uninstallDx9Compatibility();
    check(*reset==(void*)otherHook && !dx9ResetSlot,"uninstall preserves a successor hook");
    check(retailReset==resetStub,"callback remains available to a successor hook");
    uninstallDx9Compatibility();

    // The artwork session must also be safe on early return without a device.
    { reborn::LoadingArtworkSession session(nullptr,false); }
    reborn::LoadingArtwork::stop();
    check(!GetModuleHandleW(L"patrix_md.dll") && !GetModuleHandleW(L"RMDXLib.dll"),
          "console regression never loads game modules");
    check(VirtualFree(page,0,MEM_RELEASE)!=0 && VirtualFree(reserved,0,MEM_RELEASE)!=0,"release owned pages");
    printf("DX9 lifecycle checks passed=%u\n",checks);
    return 0;
}
