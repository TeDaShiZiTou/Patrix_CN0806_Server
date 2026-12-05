#include "hud_layout_fix.h"
#include "melee_hit_fix.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {

int gChecks = 0;

void check(bool condition, const char* expr, int line) {
    ++gChecks;
    if (!condition) {
        fprintf(stderr, "FAILED at line %d: %s\n", line, expr);
        exit(1);
    }
}

bool nearf(float a, float b, float eps = 1e-4f) {
    return fabsf(a - b) <= eps;
}

#define CHECK(expr) check((expr), #expr, __LINE__)

void testPromptScale() {
    using reborn::hud::computePromptScale;
    CHECK(nearf(computePromptScale(800, 600), 1.0f));
    CHECK(nearf(computePromptScale(1024, 768), 1.0f));
    CHECK(nearf(computePromptScale(1280, 720), 1.0f));
    CHECK(nearf(computePromptScale(1600, 900), 900.0f / 768.0f));
    CHECK(nearf(computePromptScale(1920, 1080), 1080.0f / 768.0f));
    CHECK(nearf(computePromptScale(2560, 1440), 1440.0f / 768.0f));
    CHECK(nearf(computePromptScale(0, 0), 1.0f));
    CHECK(nearf(computePromptScale(-100, 1080), 1.0f));

    // Narrow tall viewport caps scale so the 542px marquee never clips horizontally.
    const float narrow = computePromptScale(600, 1080);
    CHECK(narrow >= 1.0f);
    CHECK(542.0f * narrow <= 600.0f - 16.0f + 1e-3f);
}

void testLotteryReelLayout() {
    using reborn::hud::computeLotteryReelLayout;
    const auto r768 = computeLotteryReelLayout(768, 235.0f);
    CHECK(r768.deltaY == 0);
    CHECK(r768.destX == 73);
    CHECK(r768.destY == 235);
    CHECK(r768.clipRect.left == 73 && r768.clipRect.top == 235 &&
          r768.clipRect.right == 137 && r768.clipRect.bottom == 299);

    const auto r1080 = computeLotteryReelLayout(1080, 235.0f);
    CHECK(r1080.deltaY == 312);
    CHECK(r1080.destX == 73);
    CHECK(r1080.destY == 1080 - 533);
    CHECK(r1080.clipRect.left == 73 && r1080.clipRect.top == 547 &&
          r1080.clipRect.right == 137 && r1080.clipRect.bottom == 611);

    const auto r1080Top = computeLotteryReelLayout(1080, 171.0f);
    const auto r1080Bot = computeLotteryReelLayout(1080, 299.0f);
    CHECK(r1080Top.destY == 483);
    CHECK(r1080Bot.destY == 611);

    const auto r1440 = computeLotteryReelLayout(1440, 235.0f);
    CHECK(r1440.deltaY == 672);
    CHECK(r1440.destY == 1440 - 533);
    CHECK(r1440.clipRect.top == 907 && r1440.clipRect.bottom == 971);

    const auto r720 = computeLotteryReelLayout(720, 235.0f);
    CHECK(r720.deltaY == -48);
    CHECK(r720.destY == 720 - 533);
}

void testMarqueeLayout() {
    using reborn::hud::computeMarqueeLayout;
    // Full expansion (animOffset = 480) and held text (textX = 400).
    const auto m768 = computeMarqueeLayout(1024, 768, 480.0f, 400.0f);
    CHECK(nearf(m768.scale, 1.0f));
    CHECK(m768.fontPx == 16);
    CHECK(m768.outlinePx == 1);
    CHECK(m768.textCenterX == 512);
    CHECK(m768.leftBubbleDest.left + m768.rightBubbleDest.right == 1024);

    const auto m1080 = computeMarqueeLayout(1920, 1080, 480.0f, 400.0f);
    CHECK(nearf(m1080.scale, 1080.0f / 768.0f));
    CHECK(m1080.fontPx == 23);
    CHECK(m1080.outlinePx == 1);
    CHECK(m1080.textCenterX == 960);
    CHECK(abs((m1080.leftBubbleDest.left + m1080.rightBubbleDest.right) - 1920) <= 1);
    CHECK(m1080.leftBubbleDest.left > 0 && m1080.rightBubbleDest.right < 1920);
    CHECK(m1080.barHeight == 59);
    CHECK(m1080.textClip.left > m1080.leftBubbleDest.left && m1080.textClip.right < m1080.rightBubbleDest.right);

    const auto m1440 = computeMarqueeLayout(2560, 1440, 480.0f, 400.0f);
    CHECK(nearf(m1440.scale, 1.875f));
    CHECK(m1440.fontPx == 30);
    CHECK(m1440.outlinePx == 2);
    CHECK(m1440.textCenterX == 1280);
    CHECK(abs((m1440.leftBubbleDest.left + m1440.rightBubbleDest.right) - 2560) <= 1);

    // Non-finite and out-of-range inputs are clamped safely.
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const auto mNan = computeMarqueeLayout(1920, 1080, nanVal, nanVal);
    CHECK(mNan.textCenterX == 960);
    CHECK(mNan.barDest.right >= mNan.barDest.left);
    const auto mNeg = computeMarqueeLayout(1920, 1080, -50.0f, 400.0f);
    const auto mOver = computeMarqueeLayout(1920, 1080, 999.0f, 400.0f);
    CHECK(mNeg.leftBubbleDest.left > mOver.leftBubbleDest.left);
}

void testWhiteNoticeLayout() {
    using reborn::hud::computeWhiteNoticeLayout;
    const auto w768 = computeWhiteNoticeLayout(1024, 768, 300);
    CHECK(nearf(w768.scale, 1.0f));
    CHECK(w768.fontPx == 20);
    CHECK(w768.x == 362);
    CHECK(w768.y == 200);

    const auto w1080 = computeWhiteNoticeLayout(1920, 1080, 420);
    CHECK(nearf(w1080.scale, 1080.0f / 768.0f));
    CHECK(w1080.fontPx == 28);
    CHECK(w1080.x == 750);
    CHECK(w1080.y == 281);

    const auto w1440 = computeWhiteNoticeLayout(2560, 1440, 560);
    CHECK(nearf(w1440.scale, 1.875f));
    CHECK(w1440.fontPx == 38);
    CHECK(w1440.x == 1000);
    CHECK(w1440.y == 375);
}

void testStatusBarAndEventBanner() {
    using reborn::hud::computeStatusBarLayout;
    using reborn::hud::computeEventBannerRect;

    // GDeadCageWindow (baseBottomOffset=90) at 1080p: 0% fill (srcRight=285) and 100% fill (srcRight=418).
    const auto dc0 = computeStatusBarLayout(1920, 1080, 90, 285);
    CHECK(nearf(dc0.scale, 1080.0f / 768.0f));
    CHECK((dc0.bgDest.right - dc0.bgDest.left) == 305);
    CHECK((dc0.bgDest.bottom - dc0.bgDest.top) == 117);
    CHECK(abs((dc0.bgDest.left + dc0.bgDest.right) - 1920) <= 1);
    CHECK(dc0.bgDest.top == 1080 - 127);
    CHECK(dc0.fillDest.left == dc0.bgDest.left);
    CHECK((dc0.fillDest.right - dc0.fillDest.left) == 94);

    const auto dc100 = computeStatusBarLayout(1920, 1080, 90, 418);
    CHECK((dc100.fillDest.right - dc100.fillDest.left) == 281);
    CHECK(dc100.fillDest.right < dc100.bgDest.right);

    // Clamping out-of-range srcFillRight values.
    const auto dcUnder = computeStatusBarLayout(1920, 1080, 90, 100);
    CHECK(dcUnder.fillDest.right == dcUnder.fillDest.left);
    const auto dcOver = computeStatusBarLayout(1920, 1080, 90, 999);
    CHECK(dcOver.fillDest.right == dcOver.bgDest.right);

    // GTeleportWindow (baseBottomOffset=230) at 1080p and 1440p.
    const auto tp1080 = computeStatusBarLayout(1920, 1080, 230, 350);
    CHECK(tp1080.bgDest.top == 1080 - 323);
    CHECK(abs((tp1080.bgDest.left + tp1080.bgDest.right) - 1920) <= 1);

    const auto tp1440 = computeStatusBarLayout(2560, 1440, 90, 418);
    CHECK((tp1440.bgDest.right - tp1440.bgDest.left) == 407);
    CHECK((tp1440.bgDest.bottom - tp1440.bgDest.top) == 156);
    CHECK(abs((tp1440.bgDest.left + tp1440.bgDest.right) - 2560) <= 1);

    // Event banner centering & scaling.
    const RECT eb768 = computeEventBannerRect(1024, 768, 400, 60);
    CHECK(eb768.left == 312 && eb768.right == 712 && eb768.top == 5 && eb768.bottom == 65);
    const RECT eb1080 = computeEventBannerRect(1920, 1080, 400, 60);
    CHECK((eb1080.right - eb1080.left) == 563);
    CHECK((eb1080.bottom - eb1080.top) == 84);
    CHECK(abs((eb1080.left + eb1080.right) - 1920) <= 1);
}

void testCrosshairTargetNameLayout() {
    using reborn::hud::computeCrosshairTargetNameLayout;

    // 1024x768 must match retail hardcoded (0x200=512, 0x167=359) pixel-for-pixel.
    const auto c768 = computeCrosshairTargetNameLayout(1024, 768, 14, 48, 14);
    CHECK(nearf(c768.scale, 1.0f));
    CHECK(c768.fontPx == 14);
    CHECK(c768.centerX == 512 && c768.centerY == 359);
    CHECK(c768.rect.left == 464 && c768.rect.right == 560);
    CHECK(c768.rect.top == 345 && c768.rect.bottom == 373);

    // 1920x1080 centers directly above real screen center (960, 540 - 35 = 505) at 1.40625x font.
    const auto c1080 = computeCrosshairTargetNameLayout(1920, 1080, 14, 68, 20);
    CHECK(nearf(c1080.scale, 1080.0f / 768.0f));
    CHECK(c1080.fontPx == 20);
    CHECK(c1080.centerX == 960 && c1080.centerY == 505);
    CHECK((c1080.rect.left + c1080.rect.right) == 1920);
    CHECK(c1080.rect.top == 485 && c1080.rect.bottom == 525);

    // 2560x1440 scales to 1.875x at center (1280, 720 - 47 = 673).
    const auto c1440 = computeCrosshairTargetNameLayout(2560, 1440, 14, 90, 26);
    CHECK(nearf(c1440.scale, 1.875f));
    CHECK(c1440.fontPx == 26);
    CHECK(c1440.centerX == 1280 && c1440.centerY == 673);
    CHECK((c1440.rect.left + c1440.rect.right) == 2560);

    // Invalid baseFontH falls back safely to 14px.
    const auto cBad = computeCrosshairTargetNameLayout(1920, 1080, 0, -5, 0);
    CHECK(cBad.fontPx == 20 && cBad.rect.left == 960 && cBad.rect.right == 960);
}

void testMeleeConeLightsaber() {
    using namespace reborn::melee;
    const Vec3 origin = { 0.0f, 1.25f, 0.0f };
    const Vec3 forward = { 0.0f, 0.0f, 1.0f };
    const auto makeTarget = [](float x, float y, float z) {
        TargetSample s;
        s.feetPos = { x, y, z };
        s.bboxCenter = { 0.0f, 0.85f, 0.0f };
        s.bboxExtents = { 0.35f, 0.85f, 0.35f };
        return s;
    };

    // Dead-center aim at 1.4m (retail 3D distance to feet was sqrt(1.4^2+1.25^2)=1.876m > 1.5m -> FAILED;
    // also un-clamped acos(1.0000001) produced NaN -> FAILED).
    const auto centerHit = evaluateMeleeCone(origin, forward, makeTarget(0.0f, 0.0f, 1.4f), 1.5f, 80.0f, 0.30f);
    CHECK(centerHit.hit);
    CHECK(isfinite(centerHit.angleDeg) && centerHit.angleDeg <= 0.1f);
    CHECK(nearf(centerHit.horizDist, 1.4f));

    // Un-normalized direction with identical vector (tests acos clamping).
    const Vec3 nonUnitDir = { 0.0f, 0.0f, 3.7f };
    const auto unitHit = evaluateMeleeCone(origin, nonUnitDir, makeTarget(0.0f, 0.0f, 1.8f), 1.5f, 80.0f, 0.30f);
    CHECK(unitHit.hit && isfinite(unitHit.angleDeg));

    // Surface reach boundary: 1.5 + hypot(0.35, 0.35)=0.495 + 0.30 = 2.295m.
    CHECK(evaluateMeleeCone(origin, forward, makeTarget(0.0f, 0.0f, 2.20f), 1.5f, 80.0f, 0.30f).hit);
    CHECK(!evaluateMeleeCone(origin, forward, makeTarget(0.0f, 0.0f, 2.60f), 1.5f, 80.0f, 0.30f).hit);

    // Point-blank overlap hits even if slightly beside/behind weapon bone.
    CHECK(evaluateMeleeCone(origin, forward, makeTarget(0.35f, 0.0f, -0.25f), 1.5f, 80.0f, 0.30f).hit);

    // Target clearly behind attacker at 1.2m misses.
    CHECK(!evaluateMeleeCone(origin, forward, makeTarget(0.0f, 0.0f, -1.2f), 1.5f, 80.0f, 0.30f).hit);

    // Wide cleave angle (80 deg): 70 deg hits, 95 deg misses.
    const float r70 = 70.0f * 3.14159265f / 180.0f;
    const float r95 = 95.0f * 3.14159265f / 180.0f;
    CHECK(evaluateMeleeCone(origin, forward, makeTarget(1.4f * sinf(r70), 0.0f, 1.4f * cosf(r70)), 1.5f, 80.0f, 0.30f).hit);
    CHECK(!evaluateMeleeCone(origin, forward, makeTarget(1.4f * sinf(r95), 0.0f, 1.4f * cosf(r95)), 1.5f, 80.0f, 0.30f).hit);

    // Different floor height (>0.65m above head or below feet) misses.
    CHECK(!evaluateMeleeCone({ 0.0f, 3.2f, 0.0f }, forward, makeTarget(0.0f, 0.0f, 1.0f), 1.5f, 80.0f, 0.30f).hit);
    CHECK(!evaluateMeleeCone({ 0.0f, -1.0f, 0.0f }, forward, makeTarget(0.0f, 0.0f, 1.0f), 1.5f, 80.0f, 0.30f).hit);

    // Upgraded 2x giant Lightsaber (baseRange = 3.0f).
    CHECK(evaluateMeleeCone(origin, forward, makeTarget(0.0f, 0.0f, 3.4f), 3.0f, 80.0f, 0.30f).hit);
    CHECK(!evaluateMeleeCone(origin, forward, makeTarget(0.0f, 0.0f, 4.1f), 3.0f, 80.0f, 0.30f).hit);
}

void testMeleeConeKnifeAndSafety() {
    using namespace reborn::melee;
    const Vec3 origin = { 0.0f, 1.25f, 0.0f };
    const Vec3 forward = { 0.0f, 0.0f, 1.0f };
    TargetSample target;
    target.feetPos = { 0.0f, 0.0f, 1.8f };
    target.bboxCenter = { 0.0f, 0.85f, 0.0f };
    target.bboxExtents = { 0.35f, 0.85f, 0.35f };

    // Knife (MeleeRange = 2.0f, sweep cone = 45 deg, margin = 0.20f -> maxReach ~ 2.695m).
    CHECK(evaluateMeleeCone(origin, forward, target, 2.0f, 45.0f, 0.20f).hit);
    target.feetPos.z = 2.5f;
    CHECK(evaluateMeleeCone(origin, forward, target, 2.0f, 45.0f, 0.20f).hit);
    target.feetPos.z = 3.0f;
    CHECK(!evaluateMeleeCone(origin, forward, target, 2.0f, 45.0f, 0.20f).hit);

    // Knife angle: 35 deg hits, 55 deg misses.
    const float r35 = 35.0f * 3.14159265f / 180.0f;
    const float r55 = 55.0f * 3.14159265f / 180.0f;
    target.feetPos = { 1.6f * sinf(r35), 0.0f, 1.6f * cosf(r35) };
    CHECK(evaluateMeleeCone(origin, forward, target, 2.0f, 45.0f, 0.20f).hit);
    target.feetPos = { 1.6f * sinf(r55), 0.0f, 1.6f * cosf(r55) };
    CHECK(!evaluateMeleeCone(origin, forward, target, 2.0f, 45.0f, 0.20f).hit);

    // Third-person downward pitch (40 deg down toward enemy feet) still hits cleanly.
    target.feetPos = { 0.0f, 0.0f, 1.6f };
    const Vec3 pitchedDown = { 0.0f, -0.6428f, 0.7660f };
    CHECK(evaluateMeleeCone(origin, pitchedDown, target, 2.0f, 45.0f, 0.20f).hit);

    // Looking almost straight up into the sky (>75 deg pitch) rejects horizontal target.
    const Vec3 straightUp = { 0.0f, 0.98f, 0.199f };
    CHECK(!evaluateMeleeCone(origin, straightUp, target, 2.0f, 45.0f, 0.20f).hit);

    // Dual-origin right-hand weapon parallax: crosshair aimed from right-hand muzzle
    // (+0.45, 1.25, +0.30) at target (0, 0, 1.1) produces a left-angled ray that still hits.
    const Vec3 muzzle = { 0.45f, 1.25f, 0.30f };
    const Vec3 parallaxDir = { -0.45f, -0.25f, 0.80f };
    target.feetPos = { 0.0f, 0.0f, 1.1f };
    CHECK(evaluateMeleeConeDualOrigin(origin, muzzle, parallaxDir, target, 2.0f, 45.0f, 0.20f).hit);
    target.feetPos = { 0.0f, 0.0f, -1.5f };
    CHECK(!evaluateMeleeConeDualOrigin(origin, muzzle, parallaxDir, target, 2.0f, 45.0f, 0.20f).hit);

    // Non-finite and invalid arguments return hit=false without crashing.
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float infVal = std::numeric_limits<float>::infinity();
    target.feetPos = { 0.0f, 0.0f, 1.0f };
    CHECK(!evaluateMeleeCone({ nanVal, 1.0f, 0.0f }, forward, target, 2.0f, 38.0f, 0.15f).hit);
    CHECK(!evaluateMeleeCone(origin, { 0.0f, 0.0f, 0.0f }, target, 2.0f, 38.0f, 0.15f).hit);
    CHECK(!evaluateMeleeCone(origin, forward, target, 0.0f, 38.0f, 0.15f).hit);
    CHECK(!evaluateMeleeCone(origin, forward, target, infVal, 38.0f, 0.15f).hit);
    target.feetPos.x = nanVal;
    CHECK(!evaluateMeleeCone(origin, forward, target, 2.0f, 38.0f, 0.15f).hit);
}

} // namespace

int main() {
    testPromptScale();
    testLotteryReelLayout();
    testMarqueeLayout();
    testWhiteNoticeLayout();
    testStatusBarAndEventBanner();
    testCrosshairTargetNameLayout();
    testMeleeConeLightsaber();
    testMeleeConeKnifeAndSafety();
    printf("HUD and melee checks passed=%d\n", gChecks);
    return 0;
}
