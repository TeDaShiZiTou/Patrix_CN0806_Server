#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace reborn {

// Build provenance: retail patrix_md.dll (version 08061301, x86,
// SHA-256 a34aab2445cf2be4db0368f377f2a6fb3b8d484578bb65691114d021bc55c05d).
//
// Fixes high-resolution layout and scaling defects in retail 2D HUD routines:
// 1. GMotionHintWindow::drawLotteryReel (call at RVA 0x4D016 -> 0x4CDA0):
//    Retail hardcodes clipRect {73, 235, 137, 299} and reel Ys around 171/235/299,
//    whereas GMotionHintWindow::draw draws the [X] slot and charge badge at
//    (73, screenHeight - 533). Shifting reel Y and clipRect by (screenHeight - 768)
//    aligns rolling and settled lottery icons pixel-for-pixel inside the slot box.
// 2. Top announcement marquee (call at RVA 0x585EF -> 0x581C0), event banners
//    (call at RVA 0x585F7 -> 0x580D0), and lower white notice text
//    (call at RVA 0xE9BE9 -> 0xE2DD0):
//    Retail anchors them to fixed 800x600 top-left coordinates (marquee center 376,
//    hold textX 400 clipping into the right bubble; white notice at x=400, y=200)
//    at 1x size. Center horizontally and scale proportionally by height / 768.0f
//    (using native TrueType fonts via IrrlichtDevice::vt[0x4C]) when height > 768.
// 3. px_reload.tga status bars: GDeadCageWindow::draw (vtable RVA 0x13A8D8 -> 0x49B40),
//    GSpecialDamageWindow::draw (vtable RVA 0x13D928 -> 0x578A0), and
//    GTeleportWindow::draw (vtable RVA 0x13E4C8 -> 0x59E10):
//    GDeadCageWindow and GSpecialDamageWindow hardcode x=190 at 1x scale; all three
//    now center horizontally and scale proportionally with height / 768.0f.
// 4. Crosshair target nickname / PVE "NPC" label (call at RVA 0xE8AE5 -> 0xC1600):
//    Retail CGameSystem::DrawCrosshairTargetName (0xE87C0) hardcodes 1024x768 center
//    (0x200 = 512, 0x167 = 359 = 768/2 - 25), shifting the target name into the
//    upper-left quadrant at 1080p/1440p. Center at (screenW/2, screenH/2 - 25*scale)
//    and scale font height proportionally when screenH > 768 (1024x768 stays exact).
namespace hud {

struct Size2i {
    LONG width = 0;
    LONG height = 0;
};

struct LotteryReelLayout {
    LONG deltaY = 0;
    RECT clipRect = {};
    LONG destX = 73;
    LONG destY = 235;
};

struct MarqueeLayout {
    float scale = 1.0f;
    RECT barDest = {};
    RECT textClip = {};
    RECT rightBubbleDest = {};
    RECT leftBubbleDest = {};
    LONG textCenterX = 0;
    LONG barTop = 0;
    LONG barHeight = 42;
    int fontPx = 16;
    int outlinePx = 1;
};

struct WhiteNoticeLayout {
    float scale = 1.0f;
    LONG x = 0;
    LONG y = 200;
    int fontPx = 20;
};

struct StatusBarLayout {
    float scale = 1.0f;
    RECT fillDest = {};
    RECT bgDest = {};
};

struct CrosshairTargetNameLayout {
    float scale = 1.0f;
    int fontPx = 14;
    LONG centerX = 512;
    LONG centerY = 359;
    RECT rect = {};
};

inline LONG roundCoord(float value) {
    return (LONG)(value >= 0.0f ? floorf(value + 0.5f) : ceilf(value - 0.5f));
}

inline float computePromptScale(int screenW, int screenH) {
    if (screenW <= 0 || screenH <= 0) return 1.0f;
    float scale = (screenH > 768) ? ((float)screenH / 768.0f) : 1.0f;
    // Keep the 542px-wide top marquee inside the viewport with at least 8px margin per side.
    if (screenW > 32) {
        const float maxWidthScale = (float)(screenW - 16) / 542.0f;
        if (scale > maxWidthScale) scale = maxWidthScale;
    }
    if (scale < 1.0f) scale = 1.0f;
    return scale;
}

inline LotteryReelLayout computeLotteryReelLayout(int screenH, float baseSlotY) {
    LotteryReelLayout out;
    out.deltaY = (LONG)(screenH - 533) - 235;
    out.clipRect = { 73, 235 + out.deltaY, 137, 299 + out.deltaY };
    out.destX = 73;
    out.destY = roundCoord(baseSlotY) + out.deltaY;
    return out;
}

inline MarqueeLayout computeMarqueeLayout(int screenW, int screenH, float animOffset, float textX) {
    MarqueeLayout out;
    out.scale = computePromptScale(screenW, screenH);
    const float halfW = (float)screenW * 0.5f;
    // Base marquee visual span at full expansion (animOffset=480):
    // left '!' bubble [105..162], white bar [135..617], right '...' bubble [590..647].
    // Exact horizontal center of both bubbles and bar is (105 + 647) / 2 = 376.0f.
    constexpr float kBaseCenterX = 376.0f;
    auto sx = [&](float bx) -> LONG { return roundCoord(halfW + (bx - kBaseCenterX) * out.scale); };
    auto sy = [&](float by) -> LONG { return roundCoord(by * out.scale); };

    if (!isfinite(animOffset)) animOffset = 0.0f;
    if (animOffset < 0.0f) animOffset = 0.0f;
    if (animOffset > 480.0f) animOffset = 480.0f;
    if (!isfinite(textX)) textX = 400.0f;

    out.barDest = { sx(615.0f - animOffset), sy(0.0f), sx(617.0f), sy(42.0f) };
    out.textClip = { sx(112.0f), sy(0.0f), sx(602.0f), sy(40.0f) };
    out.rightBubbleDest = { sx(590.0f), sy(-9.0f), sx(590.0f + 57.0f), sy(-9.0f + 52.0f) };
    out.leftBubbleDest = { sx(585.0f - animOffset), sy(-9.0f), sx(585.0f - animOffset + 57.0f), sy(-9.0f + 52.0f) };
    // Retail state machine holds textX at 400.0 (800/2), 24px right of bar center 376.0.
    // Shift by -24.0 in base space so held messages center cleanly between the two bubbles.
    out.textCenterX = sx(textX - 24.0f);
    out.barTop = out.barDest.top;
    out.barHeight = out.barDest.bottom - out.barDest.top;
    out.fontPx = (int)roundCoord(16.0f * out.scale);
    if (out.fontPx < 16) out.fontPx = 16;
    out.outlinePx = (int)roundCoord(out.scale);
    if (out.outlinePx < 1) out.outlinePx = 1;
    return out;
}

inline WhiteNoticeLayout computeWhiteNoticeLayout(int screenW, int screenH, int measuredTextWidth) {
    WhiteNoticeLayout out;
    out.scale = computePromptScale(screenW, screenH);
    out.fontPx = (int)roundCoord(20.0f * out.scale);
    if (out.fontPx < 20) out.fontPx = 20;
    out.x = (LONG)((screenW - measuredTextWidth) / 2);
    out.y = roundCoord(200.0f * out.scale);
    return out;
}

inline StatusBarLayout computeStatusBarLayout(int screenW, int screenH, int baseBottomOffset, int srcFillRight) {
    StatusBarLayout out;
    out.scale = computePromptScale(screenW, screenH);
    const LONG scaledBgW = roundCoord(217.0f * out.scale);
    const LONG scaledH = roundCoord(83.0f * out.scale);
    const LONG left = (LONG)((screenW - scaledBgW) / 2);
    const LONG top = (LONG)screenH - roundCoord((float)baseBottomOffset * out.scale);
    int fillSrcW = srcFillRight - 218;
    if (fillSrcW < 0) fillSrcW = 0;
    if (fillSrcW > 217) fillSrcW = 217;
    const LONG scaledFillW = roundCoord((float)fillSrcW * out.scale);
    out.fillDest = { left, top, left + scaledFillW, top + scaledH };
    out.bgDest = { left, top, left + scaledBgW, top + scaledH };
    return out;
}

inline RECT computeEventBannerRect(int screenW, int screenH, int srcW, int srcH) {
    const float scale = computePromptScale(screenW, screenH);
    const LONG scaledW = roundCoord((float)srcW * scale);
    const LONG scaledH = roundCoord((float)srcH * scale);
    const LONG left = (LONG)((screenW - scaledW) / 2);
    const LONG top = roundCoord(5.0f * scale);
    return { left, top, left + scaledW, top + scaledH };
}

inline CrosshairTargetNameLayout computeCrosshairTargetNameLayout(
    int screenW, int screenH, int baseFontH, int textW, int textH) {
    CrosshairTargetNameLayout out;
    out.scale = computePromptScale(screenW, screenH);
    const int baseH = (baseFontH > 0 && baseFontH <= 48) ? baseFontH : 14;
    out.fontPx = (int)roundCoord((float)baseH * out.scale);
    if (out.fontPx < baseH) out.fontPx = baseH;
    const int w = (textW > 0) ? textW : 0;
    const int h = (textH > 0) ? textH : out.fontPx;
    out.centerX = (LONG)(screenW / 2);
    out.centerY = (LONG)(screenH / 2) - roundCoord(25.0f * out.scale);
    out.rect = { out.centerX - w, out.centerY - h, out.centerX + w, out.centerY + h };
    return out;
}

} // namespace hud

class HudLayoutFix {
    struct CallSite {
        DWORD rva;
        BYTE expected[5];
    };
    struct VtableSite {
        DWORD slotRva;
        DWORD targetRva;
    };
    struct CachedFont {
        void* device = nullptr;
        int heightPx = 0;
        int bold = 0;
        void* font = nullptr;
    };

    struct IrrStringWValue {
        const wchar_t* data;
        DWORD allocated;
        DWORD used;
        void* allocator;
    };
    using DrawOutlinedTextFn = void (__cdecl*)(void* font, IrrStringWValue text, RECT rect,
        DWORD fillColor, DWORD outlineColor, int hcenter, int vcenter);

    static constexpr int kCallSiteCount = 5;
    static constexpr CallSite kCallSites[kCallSiteCount] = {
        // 0: GMotionHintWindow::draw -> drawLotteryReel (0x4CDA0)
        { 0x4D016, { 0xE8, 0x85, 0xFD, 0xFF, 0xFF } },
        // 1: MarqueeAndEvent::draw -> Marquee::draw (0x581C0)
        { 0x585EF, { 0xE8, 0xCC, 0xFB, 0xFF, 0xFF } },
        // 2: MarqueeAndEvent::draw -> EventBanner::draw (0x580D0)
        { 0x585F7, { 0xE8, 0xD4, 0xFA, 0xFF, 0xFF } },
        // 3: CGameSystem::Draw2D -> DrawWhiteNotice (0xE2DD0)
        { 0xE9BE9, { 0xE8, 0xE2, 0x91, 0xFF, 0xFF } },
        // 4: CGameSystem::DrawCrosshairTargetName -> DrawOutlinedText (0xC1600)
        { 0xE8AE5, { 0xE8, 0x16, 0x8B, 0xFD, 0xFF } },
    };

    static constexpr int kVtableSiteCount = 3;
    static constexpr VtableSite kVtableSites[kVtableSiteCount] = {
        // 0: GDeadCageWindow::draw
        { 0x13A8D8, 0x49B40 },
        // 1: GSpecialDamageWindow::draw
        { 0x13D928, 0x578A0 },
        // 2: GTeleportWindow::draw
        { 0x13E4C8, 0x59E10 },
    };

    inline static HudLayoutFix* active = nullptr;
    BYTE* core = nullptr;
    FILE* output = nullptr;
    bool installed = false;
    DWORD savedVtable[kVtableSiteCount] = {};
    CachedFont fontCache[8] = {};
    unsigned lotteryDraws = 0;
    unsigned marqueeDraws = 0;
    unsigned whiteNoticeDraws = 0;
    unsigned deadCageDraws = 0;
    unsigned specialDamageDraws = 0;
    unsigned teleportDraws = 0;
    unsigned eventBannerDraws = 0;
    unsigned crosshairNameDraws = 0;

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

    static bool writeBytes(BYTE* target, const void* bytes, size_t count) {
        if (!isCommittedReadable(target, count)) return false;
        DWORD old = 0;
        if (!VirtualProtect(target, count, PAGE_EXECUTE_READWRITE, &old)) return false;
        memcpy(target, bytes, count);
        DWORD ignored = 0;
        VirtualProtect(target, count, old, &ignored);
        FlushInstructionCache(GetCurrentProcess(), target, count);
        return true;
    }

    static bool getScreenSize(void* driver, hud::Size2i& out) {
        if (!driver) return false;
        auto getSize = (hud::Size2i* (__thiscall*)(void*, hud::Size2i*))(*(void***)driver)[0xE0 / 4];
        if (!getSize) return false;
        getSize(driver, &out);
        return out.width > 0 && out.height > 0;
    }

    static void drawScaled(void* driver, void* tex, const RECT& dest, const RECT& src, const RECT* clip = nullptr) {
        if (!driver || !tex || dest.right <= dest.left || dest.bottom <= dest.top) return;
        const DWORD colors[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
        auto fn = (void (__thiscall*)(void*, void*, const RECT*, const RECT*, const RECT*, const DWORD*, bool))
            (*(void***)driver)[0xA4 / 4];
        if (fn) fn(driver, tex, &dest, &src, clip, colors, true);
    }

    static void drawUnscaled(void* driver, void* tex, const POINT& pos, const RECT& src, const RECT* clip = nullptr) {
        if (!driver || !tex) return;
        auto fn = (void (__thiscall*)(void*, void*, const POINT*, const RECT*, const RECT*, DWORD, bool, int))
            (*(void***)driver)[0xAC / 4];
        if (fn) fn(driver, tex, &pos, &src, clip, 0xFFFFFFFFu, true, 0);
    }

    static hud::Size2i measureText(void* font, const wchar_t* text) {
        hud::Size2i dim = {};
        if (!font || !text || !*text) return dim;
        auto fn = (hud::Size2i* (__thiscall*)(void*, hud::Size2i*, const wchar_t*))(*(void***)font)[8 / 4];
        if (fn) fn(font, &dim, text);
        return dim;
    }

    static void drawFontText(void* font, const wchar_t* text, LONG x, LONG y, DWORD color, const RECT* clip) {
        if (!font || !text || !*text) return;
        POINT pt = { x, y };
        auto fn = (void (__thiscall*)(void*, const wchar_t*, const POINT*, DWORD, const RECT*))(*(void***)font)[0];
        if (fn) fn(font, text, &pt, color, clip);
    }

    // Matches patrix_md.dll refcount grab/drop layout on Irrlicht virtual-base IReferenceCounted
    // (verified at 0x100E3023..0x100E302E and 0x100E31F9..0x100E320F).
    static void grabIrrObject(void* obj) {
        if (!obj) return;
        BYTE* p = (BYTE*)obj;
        DWORD* vbtable = *(DWORD**)(p + 4);
        if (!vbtable) return;
        int vbOff = (int)vbtable[1];
        (*(LONG*)(p + vbOff + 8)) += 1;
    }

    static void dropIrrObject(void* obj) {
        if (!obj) return;
        BYTE* p = (BYTE*)obj;
        DWORD* vbtable = *(DWORD**)(p + 4);
        if (!vbtable) return;
        int vbOff = (int)vbtable[1];
        LONG* refCount = (LONG*)(p + vbOff + 8);
        if (--(*refCount) == 0) {
            void* baseObj = p + vbOff + 4;
            auto dtor = (void (__thiscall*)(void*, int))(*(void***)baseObj)[0];
            if (dtor) dtor(baseObj, 1);
        }
    }

    void* getScaledFont(void* device, int heightPx, int bold, void* fallbackFont) {
        if (!device || heightPx <= 0 || heightPx > 96) return fallbackFont;
        for (const auto& entry : fontCache) {
            if (entry.font && entry.device == device && entry.heightPx == heightPx && entry.bold == bold) {
                return entry.font;
            }
        }
        using CreateFontFn = void* (__thiscall*)(void*, int, const char*, int, int, int, int, int, int, int);
        auto createFont = (CreateFontFn)(*(void***)device)[0x4C / 4];
        if (!createFont) return fallbackFont;
        const char* faceName = (const char*)(core + 0x146D74); // Retail GBK "黑体"
        const int atlasEdge = (heightPx >= 24) ? 512 : 256;
        void* font = createFont(device, -heightPx, faceName, bold, 0, 0, 0, 0, atlasEdge, atlasEdge);
        if (!font) return fallbackFont;
        grabIrrObject(font);
        for (auto& slot : fontCache) {
            if (!slot.font) {
                slot = { device, heightPx, bold, font };
                return font;
            }
        }
        // Evict slot 0 if cache fills across repeated resolution changes.
        dropIrrObject(fontCache[0].font);
        fontCache[0] = { device, heightPx, bold, font };
        return font;
    }

    void releaseCachedFonts() {
        for (auto& slot : fontCache) {
            if (slot.font) {
                dropIrrObject(slot.font);
                slot = {};
            }
        }
    }

    static void __fastcall onDrawLotteryReel(BYTE* window, void*, void* driver) {
        HudLayoutFix* fix = active;
        if (!fix || !window || !driver) return;
        hud::Size2i size = {};
        if (!getScreenSize(driver, size)) return;
        void* tex = *(void**)(fix->core + 0x19D0D4); // px_ItemList.tga
        if (!tex) return;

        ++fix->lotteryDraws;
        if (fix->output && fix->lotteryDraws == 1) {
            const auto sample = hud::computeLotteryReelLayout(size.height, 235.0f);
            fprintf(fix->output, "HUD lottery reel aligned screen=%ldx%ld deltaY=%ld clip=%ld,%ld,%ld,%ld\n",
                size.width, size.height, sample.deltaY,
                sample.clipRect.left, sample.clipRect.top, sample.clipRect.right, sample.clipRect.bottom);
            fflush(fix->output);
        }

        for (int i = 0; i < 3; ++i) {
            const int itemId = *(int*)(window + 0x130 + i * 8);
            if (itemId < 0 || itemId >= 6) continue;
            const float baseY = *(float*)(window + 0x134 + i * 8);
            if (!isfinite(baseY)) continue;
            const auto layout = hud::computeLotteryReelLayout(size.height, baseY);
            const RECT* src = (const RECT*)(fix->core + 0x181508 + itemId * 40);
            const POINT pos = { layout.destX, layout.destY };
            drawUnscaled(driver, tex, pos, *src, &layout.clipRect);
        }
    }

    static void __fastcall onDrawMarquee(BYTE* marquee, void*, void* driver) {
        HudLayoutFix* fix = active;
        if (!fix || !marquee || !driver) return;
        void* baseFont = *(void**)(marquee + 0x04);
        if (!baseFont) return;
        const wchar_t* text = *(const wchar_t**)(marquee + 0x10);
        const hud::Size2i baseDim = measureText(baseFont, text);
        // Preserve retail 1x text width so the marquee scroll state machine (0x57E80) keeps exact timing.
        *(int*)(marquee + 0x34) = (int)baseDim.width;

        hud::Size2i size = {};
        if (!getScreenSize(driver, size)) return;
        void* tex = *(void**)(fix->core + 0x19D0A8); // px_part06.tga
        const float animOffset = *(float*)(marquee + 0x28);
        const float textX = *(float*)(marquee + 0x2C);
        const auto layout = hud::computeMarqueeLayout(size.width, size.height, animOffset, textX);

        ++fix->marqueeDraws;
        if (fix->output && fix->marqueeDraws == 1) {
            fprintf(fix->output, "HUD marquee scaled screen=%ldx%ld scale=%.4f fontPx=%d bar=%ld,%ld,%ld,%ld\n",
                size.width, size.height, layout.scale, layout.fontPx,
                layout.barDest.left, layout.barDest.top, layout.barDest.right, layout.barDest.bottom);
            fflush(fix->output);
        }

        if (*(BYTE*)(marquee + 0x08) != 0) {
            const RECT srcBar = { 0x8D, 0x99, 0x9C, 0xC3 };
            drawScaled(driver, tex, layout.barDest, srcBar);

            void* device = *(void**)(marquee + 0x00);
            void* drawFont = (layout.fontPx > 16) ? fix->getScaledFont(device, layout.fontPx, 2, baseFont) : baseFont;
            const hud::Size2i scaledDim = measureText(drawFont, text);
            const LONG tx = layout.textCenterX - scaledDim.width / 2;
            LONG ty = layout.barTop + (layout.barHeight - scaledDim.height) / 2;
            if (ty < 0) ty = 0;

            const int colorIdx = *(int*)(marquee + 0x0C);
            DWORD textColor = 0xFFFFFFFFu;
            if (colorIdx >= 0 && colorIdx < 16) {
                textColor = *(DWORD*)(fix->core + 0x182644 + colorIdx * 24);
            }
            const LONG o = layout.outlinePx;
            static constexpr LONG kOffsets[8][2] = {
                {-1, -1}, {1, -1}, {-1, 1}, {1, 1},
                {0, -1},  {0, 1},  {-1, 0}, {1, 0}
            };
            for (const auto& d : kOffsets) {
                drawFontText(drawFont, text, tx + d[0] * o, ty + d[1] * o, 0x80000000u, &layout.textClip);
            }
            drawFontText(drawFont, text, tx, ty, textColor, &layout.textClip);
        }

        const RECT srcRightBubble = { 0x48, 0x95, 0x81, 0xC9 };
        const RECT srcLeftBubble = { 0x0B, 0x95, 0x44, 0xC9 };
        drawScaled(driver, tex, layout.rightBubbleDest, srcRightBubble);
        drawScaled(driver, tex, layout.leftBubbleDest, srcLeftBubble);
    }

    static void __fastcall onDrawEventBanner(BYTE* marquee, void*, void* driver) {
        HudLayoutFix* fix = active;
        if (!fix || !marquee || !driver) return;
        hud::Size2i size = {};
        if (!getScreenSize(driver, size)) return;
        void** textures = (void**)(fix->core + 0x19D098);
        for (int i = 0; i < 3; ++i) {
            if (*(float*)(marquee + 0x38 + i * 4) <= 0.0f) continue;
            const BYTE* entry = fix->core + 0x1825C4 + i * 0x24;
            const DWORD texIdx = *(const DWORD*)(entry + 4);
            if (texIdx >= 24u) continue;
            void* tex = textures[texIdx];
            if (!tex) continue;
            const RECT* src = (const RECT*)(entry + 16);
            const int srcW = src->right - src->left;
            const int srcH = src->bottom - src->top;
            if (srcW <= 0 || srcH <= 0) continue;
            const RECT dest = hud::computeEventBannerRect(size.width, size.height, srcW, srcH);
            drawScaled(driver, tex, dest, *src);
            ++fix->eventBannerDraws;
        }
    }

    static void __fastcall onDrawWhiteNotice(BYTE* system, void*) {
        HudLayoutFix* fix = active;
        if (!fix || !system) return;
        if (*(BYTE*)(system + 0x304) == 0) return;
        if (*(DWORD*)(system + 0x2F4) == 0) return;
        BYTE* entry0 = *(BYTE**)(system + 0x2EC);
        const wchar_t* text = entry0 ? *(const wchar_t**)entry0 : nullptr;
        if (!text || !*text) return;

        void* device = *(void**)(system + 0x0C);
        void* baseFont = *(void**)(system + 0x2E8);
        if (!device || !baseFont) return;
        auto getDriver = (void* (__thiscall*)(void*))(*(void***)device)[4 / 4];
        void* driver = getDriver ? getDriver(device) : nullptr;
        hud::Size2i size = {};
        if (!getScreenSize(driver, size)) return;

        const float scale = hud::computePromptScale(size.width, size.height);
        const int scaledPx = (int)hud::roundCoord(20.0f * scale);
        void* drawFont = (scaledPx > 20) ? fix->getScaledFont(device, scaledPx, 2, baseFont) : baseFont;
        const hud::Size2i dim = measureText(drawFont, text);
        const auto layout = hud::computeWhiteNoticeLayout(size.width, size.height, (int)dim.width);

        ++fix->whiteNoticeDraws;
        if (fix->output && fix->whiteNoticeDraws == 1) {
            fprintf(fix->output, "HUD white notice centered screen=%ldx%ld scale=%.4f fontPx=%d pos=%ld,%ld textW=%ld\n",
                size.width, size.height, layout.scale, layout.fontPx, layout.x, layout.y, dim.width);
            fflush(fix->output);
        }

        drawFontText(drawFont, text, layout.x, layout.y, 0xFFFFFFFFu, nullptr);
    }

    static void __cdecl onDrawCrosshairTargetName(void* font, IrrStringWValue text, RECT rect,
        DWORD fillColor, DWORD outlineColor, int hcenter, int vcenter) {
        HudLayoutFix* fix = active;
        if (!fix || !fix->core) return;
        auto origDraw = (DrawOutlinedTextFn)(fix->core + 0xC1600);
        void* drawFont = font;
        RECT outRect = rect;

        BYTE* system = *(BYTE**)(fix->core + 0x19C92C);
        void* device = system ? *(void**)(system + 0x0C) : nullptr;
        void* driver = nullptr;
        if (device) {
            auto getDriver = (void* (__thiscall*)(void*))(*(void***)device)[4 / 4];
            if (getDriver) driver = getDriver(device);
        }
        hud::Size2i size = {};
        if (driver && getScreenSize(driver, size) && font && text.data && *text.data) {
            const hud::Size2i origDim = measureText(font, text.data);
            const int baseH = (origDim.height > 0 && origDim.height <= 48) ? (int)origDim.height : 14;
            const auto probeLayout = hud::computeCrosshairTargetNameLayout(size.width, size.height, baseH, (int)origDim.width, baseH);
            if (probeLayout.fontPx > baseH) {
                drawFont = fix->getScaledFont(device, probeLayout.fontPx, 1, font);
            }
            const hud::Size2i curDim = (drawFont != font) ? measureText(drawFont, text.data) : origDim;
            const auto finalLayout = hud::computeCrosshairTargetNameLayout(
                size.width, size.height, baseH, (int)curDim.width, (int)curDim.height);
            outRect = finalLayout.rect;
            ++fix->crosshairNameDraws;
            if (fix->output && fix->crosshairNameDraws == 1) {
                fprintf(fix->output, "HUD crosshair name centered screen=%ldx%ld scale=%.4f fontPx=%d center=%ld,%ld rect=%ld,%ld,%ld,%ld\n",
                    size.width, size.height, finalLayout.scale, finalLayout.fontPx,
                    finalLayout.centerX, finalLayout.centerY,
                    outRect.left, outRect.top, outRect.right, outRect.bottom);
                fflush(fix->output);
            }
        }
        // Always forward text by value to retail 0xC1600 so it owns and deallocates text.data exactly once.
        origDraw(drawFont, text, outRect, fillColor, outlineColor, hcenter, vcenter);
    }

    static void drawReloadStatusBar(BYTE* core, void* driver, int baseBottomOffset, int rowTop, int srcRight) {
        hud::Size2i size = {};
        if (!getScreenSize(driver, size)) return;
        void* tex = *(void**)(core + 0x19D0EC); // px_reload.tga
        if (!tex) return;
        if (srcRight < 218) srcRight = 218;
        if (srcRight > 435) srcRight = 435;
        const auto layout = hud::computeStatusBarLayout(size.width, size.height, baseBottomOffset, srcRight);
        const RECT srcFill = { 218, rowTop, srcRight, rowTop + 83 };
        const RECT srcBg = { 0, rowTop, 217, rowTop + 83 };
        drawScaled(driver, tex, layout.fillDest, srcFill);
        drawScaled(driver, tex, layout.bgDest, srcBg);
    }

    static void __fastcall onDrawDeadCage(BYTE* win, void*, void* driver) {
        HudLayoutFix* fix = active;
        if (!fix || !win || !driver) return;
        if (*(BYTE*)(win + 0xB0) == 0) return;
        const int total = *(int*)(win + 0xC4);
        if (total == 0) return;
        const int elapsed = *(int*)(win + 0xC8);
        const double progress = 1.0 - ((double)(total - elapsed) / (double)total);
        const int delta = (int)(progress * (-133.0));
        const int srcRight = 0x11D - delta;

        ++fix->deadCageDraws;
        if (fix->output && fix->deadCageDraws == 1) {
            hud::Size2i size = {};
            if (getScreenSize(driver, size)) {
                const auto layout = hud::computeStatusBarLayout(size.width, size.height, 90, srcRight);
                fprintf(fix->output, "HUD respawn bar centered screen=%ldx%ld scale=%.4f rect=%ld,%ld,%ld,%ld\n",
                    size.width, size.height, layout.scale,
                    layout.bgDest.left, layout.bgDest.top, layout.bgDest.right, layout.bgDest.bottom);
                fflush(fix->output);
            }
        }
        drawReloadStatusBar(fix->core, driver, 90, 0x53, srcRight);
    }

    static void __fastcall onDrawSpecialDamage(BYTE* win, void*, void* driver) {
        HudLayoutFix* fix = active;
        if (!fix || !win || !driver) return;
        if (*(BYTE*)(win + 0xB0) == 0) return;
        const int total = *(int*)(win + 0xC4);
        if (total == 0) return;
        const float cur = *(float*)(win + 0xCC);
        if (!isfinite(cur)) return;
        const double progress = 1.0 - (((double)total - (double)fabsf(cur)) / (double)total);
        const int delta = (int)(progress * 133.0);
        const int srcRight = 0x11D + delta;
        const int rowTop = (cur > 0.0f) ? 0xA6 : 0xF9;
        ++fix->specialDamageDraws;
        drawReloadStatusBar(fix->core, driver, 90, rowTop, srcRight);
    }

    static void __fastcall onDrawTeleport(BYTE* win, void*, void* driver) {
        HudLayoutFix* fix = active;
        if (!fix || !win || !driver) return;
        if (*(BYTE*)(win + 0xB0) == 0) return;
        const float total = *(float*)(win + 0xC4);
        if (!isfinite(total) || total == 0.0f) return;
        const float elapsed = *(float*)(win + 0xC8);
        const double frac = (double)(total - elapsed) / (double)total;
        const int delta = (int)(frac * (-133.0));
        const int srcRight = 0x11D - delta;
        ++fix->teleportDraws;
        drawReloadStatusBar(fix->core, driver, 230, 0x14C, srcRight);
    }

public:
    bool isInstalled() const { return installed; }

    bool install(BYTE* moduleBase, FILE* log = nullptr) {
        if (installed) return true;
        if (!moduleBase || active) return false;

        for (int i = 0; i < kCallSiteCount; ++i) {
            if (!isCommittedReadable(moduleBase + kCallSites[i].rva, 5) ||
                memcmp(moduleBase + kCallSites[i].rva, kCallSites[i].expected, 5) != 0) {
                if (log) {
                    fprintf(log, "HUD layout fix verification failed at call site=%d rva=0x%lX\n",
                        i, (unsigned long)kCallSites[i].rva);
                    fflush(log);
                }
                return false;
            }
        }
        for (int i = 0; i < kVtableSiteCount; ++i) {
            BYTE* slot = moduleBase + kVtableSites[i].slotRva;
            const DWORD expectedTarget = (DWORD)(moduleBase + kVtableSites[i].targetRva);
            if (!isCommittedReadable(slot, 4) || *(DWORD*)slot != expectedTarget) {
                if (log) {
                    fprintf(log, "HUD layout fix verification failed at vtable site=%d rva=0x%lX\n",
                        i, (unsigned long)kVtableSites[i].slotRva);
                    fflush(log);
                }
                return false;
            }
            savedVtable[i] = expectedTarget;
        }

        void* callTargets[kCallSiteCount] = {
            (void*)onDrawLotteryReel,
            (void*)onDrawMarquee,
            (void*)onDrawEventBanner,
            (void*)onDrawWhiteNotice,
            (void*)onDrawCrosshairTargetName,
        };
        void* vtableTargets[kVtableSiteCount] = {
            (void*)onDrawDeadCage,
            (void*)onDrawSpecialDamage,
            (void*)onDrawTeleport,
        };

        core = moduleBase;
        output = log;
        active = this;

        int patchedCalls = 0;
        for (; patchedCalls < kCallSiteCount; ++patchedCalls) {
            BYTE* site = core + kCallSites[patchedCalls].rva;
            BYTE patch[5] = { 0xE8 };
            *(int*)(patch + 1) = (int)((BYTE*)callTargets[patchedCalls] - (site + 5));
            if (!writeBytes(site, patch, 5)) break;
        }
        int patchedVt = 0;
        if (patchedCalls == kCallSiteCount) {
            for (; patchedVt < kVtableSiteCount; ++patchedVt) {
                DWORD newPtr = (DWORD)vtableTargets[patchedVt];
                if (!writeBytes(core + kVtableSites[patchedVt].slotRva, &newPtr, 4)) break;
            }
        }
        if (patchedCalls != kCallSiteCount || patchedVt != kVtableSiteCount) {
            for (int i = 0; i < patchedVt; ++i) {
                writeBytes(core + kVtableSites[i].slotRva, &savedVtable[i], 4);
            }
            for (int i = 0; i < patchedCalls; ++i) {
                writeBytes(core + kCallSites[i].rva, kCallSites[i].expected, 5);
            }
            active = nullptr;
            core = nullptr;
            output = nullptr;
            return false;
        }

        installed = true;
        if (output) {
            fprintf(output, "HUD layout fix installed callSites=%d vtableSites=%d scaleBase=768\n",
                kCallSiteCount, kVtableSiteCount);
            fflush(output);
        }
        return true;
    }

    void restore() {
        if (!installed) return;
        for (int i = 0; i < kVtableSiteCount; ++i) {
            writeBytes(core + kVtableSites[i].slotRva, &savedVtable[i], 4);
        }
        for (int i = 0; i < kCallSiteCount; ++i) {
            writeBytes(core + kCallSites[i].rva, kCallSites[i].expected, 5);
        }
        releaseCachedFonts();
        if (output) {
            fprintf(output, "HUD layout fix released lottery=%u marquee=%u event=%u notice=%u crosshairName=%u respawn=%u special=%u teleport=%u\n",
                lotteryDraws, marqueeDraws, eventBannerDraws, whiteNoticeDraws, crosshairNameDraws,
                deadCageDraws, specialDamageDraws, teleportDraws);
            fflush(output);
        }
        active = nullptr;
        core = nullptr;
        output = nullptr;
        installed = false;
    }

    ~HudLayoutFix() { restore(); }
};

} // namespace reborn
