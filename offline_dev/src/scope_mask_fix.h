#pragma once
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <string.h>

namespace reborn {

// Retail CGameSystem::DrawScope (RVA 0xE4CA0) uses a fixed 1024-square
// mask whose aperture is centered at texture (512,384). Draw the same
// texture through the native scaled-image overload, then black out its
// uncovered screen bands. Projection and scope magnification stay native.
class ScopeMaskFix {
    using DrawScope = int (__thiscall*)(BYTE*, void*);
    struct Size { LONG width, height; };
    inline static ScopeMaskFix* active = nullptr;
    inline static IDirect3DDevice9* device = nullptr; // borrowed from the native renderer
    BYTE* callSite = nullptr;
    BYTE original[5] = {};
    DrawScope retailDraw = nullptr;
    FILE* output = nullptr;
    unsigned frames = 0, failures = 0;

    static bool isCommittedReadable(const void* address, size_t size) {
        if (!address || !size) return false;
        MEMORY_BASIC_INFORMATION mbi = {};
        if (!VirtualQuery(address, &mbi, sizeof(mbi))) return false;
        if (mbi.State != MEM_COMMIT) return false;
        const DWORD protect = mbi.Protect;
        if (protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
        const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
            PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if ((protect & readable) == 0) return false;
        const BYTE* base = (const BYTE*)mbi.BaseAddress;
        const BYTE* ptr = (const BYTE*)address;
        return ptr >= base && (size_t)((base + mbi.RegionSize) - ptr) >= size;
    }

    static bool write(BYTE* target, const BYTE* bytes, size_t count) {
        if (!isCommittedReadable(target, count)) return false;
        DWORD old = 0;
        if (!VirtualProtect(target, count, PAGE_EXECUTE_READWRITE, &old)) return false;
        memcpy(target, bytes, count);
        VirtualProtect(target, count, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, count);
        return true;
    }

    void fillOutside(const Size& size, const RECT& destination) {
        D3DRECT rectangles[4] = {};
        DWORD count = 0;
        auto append = [&](LONG x1, LONG y1, LONG x2, LONG y2) {
            if (x1 < 0) x1 = 0;
            if (y1 < 0) y1 = 0;
            if (x2 > size.width) x2 = size.width;
            if (y2 > size.height) y2 = size.height;
            if (x2 > x1 && y2 > y1) rectangles[count++] = {x1,y1,x2,y2};
        };
        append(0, 0, destination.left, size.height);
        append(destination.right, 0, size.width, size.height);
        append(0, 0, size.width, destination.top);
        append(0, destination.bottom, size.width, size.height);
        // Clear changes no render, sampler, shader, transform or depth state.
        HRESULT result = count ? (device ? device->Clear(count, rectangles, D3DCLEAR_TARGET,
            D3DCOLOR_XRGB(0,0,0), 1.0f, 0) : D3DERR_INVALIDCALL) : D3D_OK;
        ++frames;
        if (FAILED(result)) ++failures;
        if (output && (frames == 1 || (FAILED(result) && failures == 1))) {
            fprintf(output, "Scope mask frame width=%ld height=%ld bands=%lu hr=%08lX scaledTexture=%ld,%ld,%ld,%ld scale=%.6f\n",
                size.width, size.height, count, (DWORD)result, destination.left, destination.top,
                destination.right, destination.bottom, size.height/768.0);
            fflush(output);
        }
    }

    static int __fastcall draw(BYTE* system, void*, void* driver) {
        ScopeMaskFix* fix = active;
        if (*(int*)(system+0xF40) <= 0) return fix->retailDraw(system, driver);
        BYTE* core = (BYTE*)fix->retailDraw-0xE4CA0;
        BYTE* manager = *(BYTE**)(system+0xE80);
        auto findPlayer = (BYTE* (__thiscall*)(void*, DWORD))(core+0x12DD0);
        BYTE* player = manager ? findPlayer(manager, *(DWORD*)(system+0xF14)) : nullptr;
        BYTE* unit = player ? *(BYTE**)(player+0xAC) : nullptr;
        if (!unit || !driver) return fix->retailDraw(system, driver);
        DWORD slot = *(DWORD*)(unit+0x12C);
        BYTE* gun = slot < 6 ? *(BYTE**)(unit+0x90+slot*4) : nullptr;
        if (!gun) return fix->retailDraw(system, driver);
        auto getTextureType = (unsigned (__thiscall*)(BYTE*))(core+0x915F0);
        // Retail patrix_md.dll 0xE206B initializes 0x60 bytes (24 pointers) at core+0x19D098.
        const unsigned textureType = getTextureType(gun);
        if (textureType >= 24u) return fix->retailDraw(system, driver);
        void* texture = ((void**)(core+0x19D098))[textureType];
        if (!texture) return fix->retailDraw(system, driver);
        Size size = {};
        auto getSize = (Size* (__thiscall*)(void*, Size*))(*(void***)driver)[0xE0/4];
        getSize(driver, &size);
        if (size.width <= 0 || size.height <= 0) return fix->retailDraw(system, driver);
        const LONG edge = MulDiv(1024, size.height, 768);
        const LONG left = size.width/2-edge/2;
        const LONG top = size.height/2-MulDiv(384, size.height, 768);
        const RECT source = {0,0,1024,1024};
        const RECT destination = {left,top,left+edge,top+edge};
        const DWORD colors[4] = {0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF};
        auto drawScaled = (void (__thiscall*)(void*,void*,const RECT*,const RECT*,const RECT*,const DWORD*,bool))
            (*(void***)driver)[0xA4/4];
        drawScaled(driver, texture, &destination, &source, nullptr, colors, true);
        fix->fillOutside(size, destination);
        return 0;
    }

public:
    static void attach(IDirect3DDevice9* value) { device = value; }

    bool install(BYTE* core, FILE* log) {
        const BYTE expected[] = {0xE8,0xA6,0x8E,0xFF,0xFF};
        if (active || memcmp(core+0xEBDF5, expected, sizeof(expected))) return false;
#ifdef REBORN_GUNPLAY_QA
        if (GetEnvironmentVariableA("REBORN_QA_SCOPE_MASK_CONTROL", nullptr, 0)) {
            if (log) fprintf(log, "Scope mask QA control nativeRectangle=1\n");
            return true;
        }
#endif
        callSite = core+0xEBDF5;
        memcpy(original, callSite, sizeof(original));
        retailDraw = (DrawScope)(core+0xE4CA0);
        output = log;
        BYTE replacement[5] = {0xE8};
        *(int*)(replacement+1) = (int)((BYTE*)draw-(callSite+5));
        active = this;
        if (!write(callSite, replacement, sizeof(replacement))) {
            active = nullptr;callSite = nullptr;return false;
        }
        if (output) {
            fprintf(output, "Scope mask repair installed nativeTexture=1024 nativeCenter=512,384 scaleByHeight=768 outerBlack=1\n");
            fflush(output);
        }
        return true;
    }

    void restore() {
        if (callSite) {
            write(callSite, original, sizeof(original));
            if (output) {
                fprintf(output, "Scope mask released frames=%u failed=%u\n", frames, failures);
                fflush(output);
            }
        }
        active = nullptr;device = nullptr;callSite = nullptr;output = nullptr;
    }
    ~ScopeMaskFix() { restore(); }
};
}
