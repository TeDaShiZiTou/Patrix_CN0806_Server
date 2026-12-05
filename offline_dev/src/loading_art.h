#pragma once
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>

namespace reborn {

// A local illustration drawn only during native match loading. The retail
// loading footer stays above an untouched black band at the bottom.
class LoadingArtwork {
    using EndSceneFn = HRESULT (WINAPI*)(IDirect3DDevice9*);
    using LoadTextureFn = HRESULT (WINAPI*)(IDirect3DDevice9*, LPCWSTR, UINT, UINT,
        UINT, DWORD, D3DFORMAT, D3DPOOL, DWORD, DWORD, D3DCOLOR, void*,
        PALETTEENTRY*, IDirect3DTexture9**);
    struct Vertex { float x, y, z, rhw; DWORD color; float u, v; };
    inline static bool enabled = false;
    inline static FILE* output = nullptr;
    inline static IDirect3DDevice9* target = nullptr;
    inline static IDirect3DTexture9* texture = nullptr;
    inline static IDirect3DStateBlock9* state = nullptr;
    inline static void** endSceneSlot = nullptr;
    inline static EndSceneFn originalEndScene = nullptr;
    inline static unsigned frames = 0, failed = 0;
    inline static UINT width = 0, height = 0;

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

    static bool writeSlot(void** slot, void* value) {
        if (!isCommittedReadable(slot, sizeof(void*))) return false;
        DWORD old = 0;
        if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
        *slot = value;
        VirtualProtect(slot, sizeof(void*), old, &old);
        return true;
    }

    static HRESULT quad(IDirect3DDevice9* device, float y0, float y1,
                        float u0, float u1, float v0, float v1, DWORD c0, DWORD c1) {
        const Vertex vertices[] = {
            {-0.5f, y0-0.5f, 0, 1, c0, u0, v0},
            {(float)width-0.5f, y0-0.5f, 0, 1, c0, u1, v0},
            {-0.5f, y1-0.5f, 0, 1, c1, u0, v1},
            {(float)width-0.5f, y1-0.5f, 0, 1, c1, u1, v1},
        };
        return device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(Vertex));
    }

    static void draw(IDirect3DDevice9* device) {
        if (!enabled || device != target || !texture || !state || !width || !height) return;
        const float footer = (float)((height*14u/100u > 120u) ? height*14u/100u : 120u);
        const float bottom = (float)height-footer;
        if (bottom <= 1.0f) return;
        if (FAILED(state->Capture())) { ++failed; return; }
        const float fade = bottom-((float)height*0.10f);
        // Fill the available region without stretching. Crop the lower edge
        // on widescreen and center horizontally on 4:3, retaining every face.
        const float imageAspect = 1600.0f/900.0f;
        const float viewAspect = (float)width/bottom;
        float u0=0, u1=1, v1=1;
        if (viewAspect < imageAspect) {
            const float visible = viewAspect/imageAspect;
            u0=(1-visible)*0.5f; u1=1-u0;
        } else v1=imageAspect/viewAspect;
        const D3DVIEWPORT9 viewport = {0, 0, width, height, 0, 1};
        device->SetViewport(&viewport);
        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
        device->SetRenderState(D3DRS_ZENABLE, FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device->SetRenderState(D3DRS_LIGHTING, FALSE);
        device->SetRenderState(D3DRS_FOGENABLE, FALSE);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
        device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
        device->SetTexture(0, texture);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
        const float fadeV=v1*fade/bottom;
        const HRESULT first=quad(device, 0, fade, u0, u1, 0, fadeV, 0xffffffff, 0xffffffff);
        const HRESULT second=quad(device, fade, bottom, u0, u1, fadeV, v1, 0xffffffff, 0xff000000);
        const HRESULT restored=state->Apply();
        if (FAILED(first) || FAILED(second) || FAILED(restored)) ++failed;
        else {
            if (!frames && output) {
                fprintf(output, "Loading artwork firstDraw=%ux%u footerPx=%.0f uv=%.4f,%.4f,%.4f nativeFooter=1\n",
                    width, height, footer, u0, u1, v1);
                fflush(output);
            }
            ++frames;
        }
    }

    static void resolveArtPath(wchar_t (&out)[MAX_PATH]) {
        const wchar_t* rel = L"offline_dev/resources/data/loading/reborn-rooftops.jpg";
        wchar_t exe[MAX_PATH] = {};
        DWORD len = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            wchar_t* slash = wcsrchr(exe, L'\\');
            if (slash) {
                *slash = 0;
                if (swprintf_s(out, L"%s\\offline_dev\\resources\\data\\loading\\reborn-rooftops.jpg", exe) > 0 &&
                    GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) {
                    return;
                }
            }
        }
        wcscpy_s(out, rel);
    }

    static HRESULT WINAPI endScene(IDirect3DDevice9* device) {
        draw(device);
        return originalEndScene(device);
    }

public:
    static void begin(FILE* log, bool allow) {
        stop();
        output=log; enabled=allow; frames=failed=0;
#ifdef REBORN_MOVEMENT_QA
        if (GetEnvironmentVariableA("REBORN_QA_LOADING_ART_CONTROL", nullptr, 0)) enabled=false;
#endif
    }

    static void onBeforeReset(IDirect3DDevice9* device) {
        if (!device || device != target) return;
        // IDirect3DStateBlock9 lives in D3DPOOL_DEFAULT and must be released before Reset().
        if (state) { state->Release(); state = nullptr; }
    }

    static void onAfterReset(IDirect3DDevice9* device, HRESULT resetHr) {
        if (!device || device != target) return;
        if (!enabled || FAILED(resetHr)) { stop(); return; }
        HRESULT hr = device->CreateStateBlock(D3DSBT_ALL, &state);
        IDirect3DSurface9* back = nullptr; D3DSURFACE_DESC desc = {};
        if (SUCCEEDED(hr)) hr = device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
        if (SUCCEEDED(hr)) hr = back->GetDesc(&desc);
        if (back) back->Release();
        if (SUCCEEDED(hr)) { width = desc.Width; height = desc.Height; }
        else stop();
    }

    static void attach(IDirect3DDevice9* device) {
        if (!enabled || !device || target) return;
        wchar_t path[MAX_PATH] = {};
        resolveArtPath(path);
        HMODULE d3dx=GetModuleHandleW(L"d3dx9_27.dll");
        auto load=d3dx ? (LoadTextureFn)GetProcAddress(d3dx, "D3DXCreateTextureFromFileExW") : nullptr;
        const DWORD started=GetTickCount();
        // The shipped D3DX runtime decodes this small local JPEG once. One
        // managed mip level survives device loss; no extra render target.
        HRESULT hr=(load && GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES)
            ? load(device, path, (UINT)-2, (UINT)-2, 1, 0, D3DFMT_X8R8G8B8,
                D3DPOOL_MANAGED, 3, 3, 0, nullptr, nullptr, &texture) : E_FAIL;
        if (SUCCEEDED(hr)) hr=device->CreateStateBlock(D3DSBT_ALL, &state);
        IDirect3DSurface9* back=nullptr; D3DSURFACE_DESC desc={};
        if (SUCCEEDED(hr)) hr=device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
        if (SUCCEEDED(hr)) hr=back->GetDesc(&desc);
        if (back) back->Release();
        if (SUCCEEDED(hr)) {
            void** slot=(*(void***)device)+42;
            originalEndScene=(EndSceneFn)*slot;
            if (!writeSlot(slot, (void*)&endScene)) hr=E_FAIL;
            else { endSceneSlot=slot; target=device; width=desc.Width; height=desc.Height; }
        }
        if (output) {
            fprintf(output, "Loading artwork ready=%d loadMs=%lu hr=%08lX path=offline_dev/resources/data/loading/reborn-rooftops.jpg\n",
                SUCCEEDED(hr)?1:0, (unsigned long)(GetTickCount()-started), (unsigned long)hr);
            fflush(output);
        }
        if (FAILED(hr)) stop(); // Keep the responsive native footer as fallback.
    }

    static void stop(FILE* log=nullptr) {
        enabled=false;
        if (endSceneSlot && isCommittedReadable(endSceneSlot, sizeof(void*)) && *endSceneSlot==(void*)&endScene)
            writeSlot(endSceneSlot, (void*)originalEndScene);
        endSceneSlot=nullptr;
        if (state) { state->Release(); state=nullptr; }
        if (texture) { texture->Release(); texture=nullptr; }
        target=nullptr;
        if (log) {
            fprintf(log, "Loading artwork released frames=%u failed=%u textures=0 hook=0\n", frames, failed);
            fflush(log);
        }
        output=nullptr;
    }
};

class LoadingArtworkSession {
public:
    LoadingArtworkSession(FILE* log, bool allow) { LoadingArtwork::begin(log, allow); }
    ~LoadingArtworkSession() { LoadingArtwork::stop(); }
};

} // namespace reborn
