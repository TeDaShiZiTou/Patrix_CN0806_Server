#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <limits>
#include "pve_hit_fix.h"
#include "pvp_bots.h"
#include "offline_frontend.h"
#include "local_pvp.h"
#include "bot_visible_motion.h"
#include "room_player_count.h"

static int gPassed = 0;
static void check(bool ok, const char* msg) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", msg);
        ExitProcess(2);
    }
    ++gPassed;
}

static void* gTestEntry = nullptr;
static void* gTestNode = nullptr;
static void* gTestBullet = nullptr;
static int gTestResult = -1;

// Execute a patched x86 site on synthetic node/bullet memory without touching
// stack-frame variables after clobbering EBP.
static int runPatchedSite(BYTE* base, DWORD rva, int siteIndex, void* node, void* bullet) {
    gTestEntry = base + rva;
    gTestNode = node;
    gTestBullet = bullet;
    gTestResult = -1;
    if (siteIndex == 0) { // ebp=node, ebx=bullet
        __asm {
            push ebp
            push ebx
            mov eax, gTestEntry
            mov ebx, gTestBullet
            mov ebp, gTestNode
            call eax
            pop ebx
            pop ebp
            mov gTestResult, eax
        }
    } else if (siteIndex == 1 || siteIndex == 2) { // edi=node, esi=bullet
        __asm {
            push edi
            push esi
            mov eax, gTestEntry
            mov edi, gTestNode
            mov esi, gTestBullet
            call eax
            pop esi
            pop edi
            mov gTestResult, eax
        }
    } else if (siteIndex == 3 || siteIndex == 4) { // ebx=node, ebp=bullet
        __asm {
            push ebx
            push ebp
            mov eax, gTestEntry
            mov ebx, gTestNode
            mov ebp, gTestBullet
            call eax
            pop ebp
            pop ebx
            mov gTestResult, eax
        }
    } else if (siteIndex == 5) { // esi=node, ebp=bullet
        __asm {
            push esi
            push ebp
            mov eax, gTestEntry
            mov esi, gTestNode
            mov ebp, gTestBullet
            call eax
            pop ebp
            pop esi
            mov gTestResult, eax
        }
    } else if (siteIndex == 6) { // ecx=node, esi=bullet
        __asm {
            push ecx
            push esi
            mov eax, gTestEntry
            mov ecx, gTestNode
            mov esi, gTestBullet
            call eax
            pop esi
            pop ecx
            mov gTestResult, eax
        }
    }
    return gTestResult;
}

static void testPveHitFix() {
    BYTE* fakeMod = (BYTE*)VirtualAlloc(nullptr, 0x80000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    check(fakeMod != nullptr, "allocate synthetic patrix_md image");
    memset(fakeMod, 0xCC, 0x80000);

    struct SiteDef { DWORD rva, skip, resume; BYTE len; BYTE bytes[18]; };
    const SiteDef defs[7] = {
        {0x64965, 0x64D92, 0x64977, 18, {0x8B,0x85,0x9C,0x18,0x00,0x00, 0x3B,0x83,0xB8,0x00,0x00,0x00, 0x0F,0x84,0x1B,0x04,0x00,0x00}},
        {0x65553, 0x6559A, 0x65561, 14, {0x8B,0x87,0x9C,0x18,0x00,0x00, 0x3B,0x86,0xB8,0x00,0x00,0x00, 0x74,0x39}},
        {0x66F53, 0x66F9A, 0x66F61, 14, {0x8B,0x87,0x9C,0x18,0x00,0x00, 0x3B,0x86,0xB8,0x00,0x00,0x00, 0x74,0x39}},
        {0x68A18, 0x68DA8, 0x68A2A, 18, {0x8B,0x83,0x9C,0x18,0x00,0x00, 0x3B,0x85,0xB8,0x00,0x00,0x00, 0x0F,0x84,0x7E,0x03,0x00,0x00}},
        {0x695A1, 0x69953, 0x695B3, 18, {0x8B,0x83,0x9C,0x18,0x00,0x00, 0x3B,0x85,0xB8,0x00,0x00,0x00, 0x0F,0x84,0xA0,0x03,0x00,0x00}},
        {0x6CCE6, 0x6CD2C, 0x6CCF4, 14, {0x8B,0x86,0x9C,0x18,0x00,0x00, 0x3B,0x85,0xB8,0x00,0x00,0x00, 0x74,0x38}},
        {0x6426B, 0x642F6, 0x64279, 14, {0x8B,0x81,0x9C,0x18,0x00,0x00, 0x3B,0x86,0xB8,0x00,0x00,0x00, 0x75,0x7D}},
    };

    // Must fail on mismatched bytes before writing anything.
    reborn::PveHitSelfFilterFix fix;
    check(!fix.install(fakeMod), "reject mismatched module bytes");

    const BYTE ret1[] = { 0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3 }; // mov eax, 1; ret
    const BYTE ret0[] = { 0xB8, 0x00, 0x00, 0x00, 0x00, 0xC3 }; // mov eax, 0; ret
    for (const auto& d : defs) {
        memcpy(fakeMod + d.rva, d.bytes, d.len);
        memcpy(fakeMod + d.skip, ret1, sizeof(ret1));
        memcpy(fakeMod + d.resume, ret0, sizeof(ret0));
    }

    check(fix.install(fakeMod), "install all 7 PVE hit self-filter trampolines");

    static BYTE nodeBuf[0x2000];
    static BYTE bulletBuf[0x200];
    auto setActor = [&](DWORD nodeId, DWORD nodeTag, DWORD bulletId, DWORD bulletTag) {
        *(DWORD*)(nodeBuf + 0x189C) = nodeId;
        *(DWORD*)(nodeBuf + 0x18A0) = nodeTag;
        *(DWORD*)(bulletBuf + 0xB8) = bulletId;
        *(DWORD*)(bulletBuf + 0xBC) = bulletTag;
    };

    for (int s = 0; s < 6; ++s) {
        // Player 0 shooting self -> skipped (1)
        setActor(0, 0, 0, 0);
        check(runPatchedSite(fakeMod, defs[s].rva, s, nodeBuf, bulletBuf) == 1, "player0 bullet skips player0");
        // Player 0 shooting NPC #0 (id=0, tag=0x32) -> NOT skipped (0)!
        setActor(0, 0x32, 0, 0);
        check(runPatchedSite(fakeMod, defs[s].rva, s, nodeBuf, bulletBuf) == 0, "player0 bullet hits NPC #0");
        // Coop Player 1 (id=1, seat=1) shooting NPC #1 (id=1, tag=0x32) -> NOT skipped (0)!
        setActor(1, 0x32, 1, 1);
        check(runPatchedSite(fakeMod, defs[s].rva, s, nodeBuf, bulletBuf) == 0, "coop player1 bullet hits NPC #1");
        // NPC #0 shooting self -> skipped (1)
        setActor(0, 0x32, 0, 0x32);
        check(runPatchedSite(fakeMod, defs[s].rva, s, nodeBuf, bulletBuf) == 1, "NPC #0 bullet skips NPC #0");
        // NPC #0 shooting Player 0 -> NOT skipped (0)!
        setActor(0, 0, 0, 0x32);
        check(runPatchedSite(fakeMod, defs[s].rva, s, nodeBuf, bulletBuf) == 0, "NPC #0 bullet hits player0");
        // Player 0 shooting NPC #1 -> NOT skipped (0)
        setActor(1, 0x32, 0, 0);
        check(runPatchedSite(fakeMod, defs[s].rva, s, nodeBuf, bulletBuf) == 0, "player0 bullet hits NPC #1");
    }

    // Site 6 (0x6426B): NPC bullet self-NPC branch (skip=0x642F6 -> 1, resume=0x64279 -> 0)
    setActor(0, 0x32, 0, 0x32);
    check(runPatchedSite(fakeMod, defs[6].rva, 6, nodeBuf, bulletBuf) == 0, "site 6 enters NPC-self branch only for NPC tag 0x32");
    setActor(0, 0, 0, 0x32);
    check(runPatchedSite(fakeMod, defs[6].rva, 6, nodeBuf, bulletBuf) == 1, "site 6 skips NPC-self branch for Player 0 (tag 0)");
    setActor(1, 0x32, 0, 0x32);
    check(runPatchedSite(fakeMod, defs[6].rva, 6, nodeBuf, bulletBuf) == 1, "site 6 skips NPC-self branch for different NPC id");

    fix.restore();
    for (const auto& d : defs) {
        check(memcmp(fakeMod + d.rva, d.bytes, d.len) == 0, "restore restores exact original retail bytes");
    }
    VirtualFree(fakeMod, 0, MEM_RELEASE);
}

static void testRosterAndMath() {
    using namespace reborn::bots;

    // PVE fills friendly seats; training retains its native single actor.
    auto pvePlan = buildRosterPlan(6, 1u, 16);
    check(pvePlan.botCount == 15 && pvePlan.botMask == 0xfffeu && pvePlan.fullMask == 0xffffu, "PVE fills sixteen total seats");
    for(int count:{0,1,2,4,6,8,10,12,14,16,32})for(DWORD mask:{1u,3u,5u,9u,15u}){
        auto plan=buildRosterPlan(6,mask,count);
        check(plan.humanMask==mask && !(plan.botMask&mask),"PVE preserves sparse human seats");
        int expected=count<2?plan.humanCount:(std::max)(plan.humanCount,(std::min)(16,count));
        check(plan.totalPlayers==expected && plan.botCount==expected-plan.humanCount,"PVE count includes humans and never adds an opposing team");
        for(int seat=0;seat<16;++seat)if(plan.fullMask&(1u<<seat))check(plan.team[seat]==0,"all PVE actors share team zero");
    }
    for(int index=0;index<=8;++index){
        int count=reborn::room::playersForIndex(index);
        check(count==(index==8?1:(index+1)*2),"native count menu retains existing indices and adds solo");
        check(reborn::room::indexForPlayers(count)==index,"count selection reopens without index drift");
    }
    auto trPlan = buildRosterPlan(3, 1u, 8);
    check(trPlan.botCount == 0 && trPlan.botMask == 0, "mode 3 Training excludes bots");

    // Legacy 0 targetPlayers disables bots.
    auto legPlan = buildRosterPlan(0, 1u, 0);
    check(legPlan.botCount == 0 && legPlan.fullMask == 1u, "legacy targetPlayers=0 disables bots");

    // 2/4/6/8/10/12/14/16 players in Team modes (0 and 5) balance Team 0 & Team 1 equally.
    for (int mode : {0, 5}) {
        for (int n : {2, 4, 6, 8, 10, 12, 14, 16}) {
            auto p = buildRosterPlan(mode, 1u, n);
            check(p.totalPlayers == n && p.botCount == n - 1 && p.humanCount == 1, "solo PVP fills exact target count");
            int t0 = 0, t1 = 0;
            for (int s = 0; s < 16; ++s) {
                if (!(p.fullMask & (1u << s))) continue;
                if (p.team[s] == 0) ++t0; else ++t1;
                if (p.botMask & (1u << s)) {
                    check(p.roleId[s] == kBotRoleIdBase + (DWORD)s, "unique bot roleId");
                    check(p.avatar[s] != 0 && isBotCatalogWeaponIndex(p.weapons[s][0]), "valid bot avatar & primary");
                }
            }
            check(t0 == n / 2 && t1 == n - n / 2, "even team balance for solo + bots");
        }
    }

    // LAN 3 humans (seats 0, 1, 2) + target 8 -> 5 bots, 4v4 balanced!
    auto lanPlan = buildRosterPlan(5, 0x7u, 8);
    check(lanPlan.totalPlayers == 8 && lanPlan.humanCount == 3 && lanPlan.botCount == 5, "LAN 3 humans + 5 bots = 8");
    int lt0 = 0, lt1 = 0;
    for (int s = 0; s < 16; ++s) if (lanPlan.fullMask & (1u << s)) { if (lanPlan.team[s] == 0) ++lt0; else ++lt1; }
    check(lt0 == 4 && lt1 == 4, "LAN 3 humans + 5 bots balances 4v4");

    // LAN 2 same-team humans (seats 0 & 2 -> mask 0b0101) + target 6 -> preserves seats 0 & 2, fills 1/3/4/5 (3v3)!
    auto sameTeamPlan = buildRosterPlan(0, 0x5u, 6);
    check(sameTeamPlan.humanMask == 0x5u && sameTeamPlan.humanCount == 2 && sameTeamPlan.botCount == 4 && sameTeamPlan.totalPlayers == 6,
          "LAN same-team mask 0b0101 preserves seats 0 & 2 and adds 4 bots");
    check((sameTeamPlan.botMask & 0x5u) == 0 && sameTeamPlan.botMask == 0x3Au && sameTeamPlan.fullMask == 0x3Fu,
          "LAN same-team bots never overwrite human seats 0 & 2");
    int st0 = 0, st1 = 0;
    for (int s = 0; s < 16; ++s) if (sameTeamPlan.fullMask & (1u << s)) { if (sameTeamPlan.team[s] == 0) ++st0; else ++st1; }
    check(st0 == 3 && st1 == 3, "LAN same-team 2 humans + 4 bots balances 3v3");

    // LAN 2 same-team humans with AutoBot=0 (target=0) -> pure human match, 0 bots, seats 0 & 2 preserved.
    auto noBotLan = buildRosterPlan(5, 0x5u, 0);
    check(noBotLan.humanMask == 0x5u && noBotLan.fullMask == 0x5u && noBotLan.botMask == 0 && noBotLan.botCount == 0,
          "LAN AutoBot=0 spawns zero bots and keeps sparse humanMask 0b0101");

    // LAN 2 same-team humans with AutoBot=1 and shrunk 2-slot room -> auto-balances 2v2 so match is never 2v0!
    auto sameTeamShrunk = buildRosterPlan(5, 0x5u, 2);
    check(sameTeamShrunk.humanMask == 0x5u && sameTeamShrunk.botCount == 2 && sameTeamShrunk.totalPlayers == 4,
          "LAN same-team AutoBot=1 with 2 slots adds 2 opposing bots instead of 2v0");
    check((sameTeamShrunk.botMask & 0x5u) == 0 && sameTeamShrunk.botMask == 0xAu && sameTeamShrunk.fullMask == 0xFu,
          "LAN same-team 2v2 places bots on seats 1 & 3 without touching human seats 0 & 2");

    // Coin Mode (mode 4) 6 players -> 6 distinct FFA teams 0..5.
    auto coinPlan = buildRosterPlan(4, 1u, 6);
    check(coinPlan.totalPlayers == 6 && coinPlan.botCount == 5 && coinPlan.fullMask == 0x3Fu, "coin mode 6 players");
    for (int s = 0; s < 6; ++s) check(coinPlan.team[s] == s, "coin mode distinct team per seat");

    // Aim math verification (Patrix convention: 0 yaw = +Z, +90 = +X, negative pitch = up).
    float origin[3] = {0.0f, 1.0f, 0.0f};
    float targetZ[3] = {0.0f, 1.0f, 10.0f};
    float pitch = 99.0f, yaw = 99.0f;
    computeAimAngles(origin, targetZ, pitch, yaw);
    check(fabsf(pitch) < 0.01f && fabsf(yaw) < 0.01f, "aim along +Z gives pitch=0 yaw=0");
    float targetUpX[3] = {10.0f, 11.0f, 0.0f};
    computeAimAngles(origin, targetUpX, pitch, yaw);
    check(fabsf(pitch - (-45.0f)) < 0.05f && fabsf(yaw - 90.0f) < 0.05f, "aim along +X +Y gives pitch=-45 yaw=90");

    // Angle stepping across +/-180 wrap boundary.
    float stepped = stepAngleDeg(175.0f, -175.0f, 6.0f);
    check(fabsf(stepped - (-179.0f)) < 0.05f, "angle stepping takes shortest wrap path");

    // Movement animation enum checks.
    check(computeMoveAnim(0.0f, 0.0f, 0.0f, false) == 0x24, "idle anim 0x24");
    check(computeMoveAnim(0.0f, 5.0f, 0.0f, false) == 0x1B, "forward anim 0x1B");
    check(computeMoveAnim(0.0f, -5.0f, 0.0f, false) == 0x1C, "backward anim 0x1C");
    check(computeMoveAnim(5.0f, 0.0f, 0.0f, false) == 0x1D, "strafe right anim 0x1D");
    check(computeMoveAnim(-5.0f, 0.0f, 0.0f, false) == 0x1E, "strafe left anim 0x1E");
    check(computeMoveAnim(0.0f, 5.0f, 0.0f, true) == 0x1A, "airborne anim 0x1A");

    // 16-seat Coin Mode settlement outcome.
    int coins[16] = {};
    bool valid[16] = {};
    for (int i = 0; i < 8; ++i) { coins[i] = i * 5; valid[i] = true; }
    coins[0] = 50;
    auto w0 = reborn::pvp::coinModeOutcomeN(coins, valid, 16, 0);
    auto l7 = reborn::pvp::coinModeOutcomeN(coins, valid, 16, 7);
    check(w0.won == 1 && w0.outcome == 1 && l7.won == 0 && l7.outcome == 0, "16-seat coin mode sole winner");
    coins[5] = 50;
    auto t0 = reborn::pvp::coinModeOutcomeN(coins, valid, 16, 0);
    check(t0.won == 0 && t0.outcome == 2, "16-seat coin mode tie draw");

    // Profile normalization & round trip for itemMode / botTargetPlayers.
    reborn::Profile p;
    p.mode = 0; p.itemMode = 1; p.botTargetPlayers = 12;
    reborn::normalize(p);
    check(p.itemMode == 1 && p.botTargetPlayers == 12, "profile preserves itemMode & botTargetPlayers for mode 0");
    p.mode = 6; p.itemMode = 1; p.botTargetPlayers = 12;
    reborn::normalize(p);
    check(p.itemMode == 0 && p.botTargetPlayers == 12, "PVE profile retains teammate target and strips item mode");

    // Weapon fallback slot selection (no slot-0 ping-pong, melee rush when all firearms dry).
    check(chooseBestCombatSlot(30, 90, true, 12, 36, true) == 0, "primary with mag+reserve stays slot 0");
    check(chooseBestCombatSlot(0, 30, true, 12, 36, true) == 0, "primary with reserve stays slot 0 for reload");
    check(chooseBestCombatSlot(0, 0, true, 12, 0, true) == 1, "dry primary falls back to sidearm slot 1");
    check(chooseBestCombatSlot(0, 0, true, 0, 24, true) == 1, "dry primary falls back to sidearm with reserve");
    check(chooseBestCombatSlot(0, 0, true, 0, 0, true) == 2, "both firearms dry falls back to melee slot 2");
    check(chooseBestCombatSlot(0, 0, false, -1, -1, true) == 2, "dry primary without sidearm falls back to melee slot 2");
    check(chooseBestCombatSlot(-1, -1, true, 0, 0, true) == 0, "unknown ammo pointers keep slot 0");

    // Jump-over physics: 1.50m crate jump arc (initial vy=7.6) climbs and lands cleanly without freezing.
    {
        Vec3 pos = { 0.0f, 0.0f, 0.0f };
        Vec3 vel = { 0.0f, 7.6f, 0.0f };
        bool airborne = true;
        bool climbed = false;
        for (int tick = 0; tick < 30; ++tick) {
            float crateY = 1.50f;
            auto step = integrateBotMotion(pos, vel, airborne, 0.0f, 5.0f, 0.033f, false, true, crateY, true, 0.0f);
            pos = step.pos; vel = step.vel; airborne = step.airborne;
            if (step.horizontalAccepted && !airborne && fabsf(pos.y - crateY) < 0.01f) { climbed = true; break; }
        }
        check(climbed && !airborne && pos.z > 0.1f, "bot jump arc climbs 1.50m crate and lands cleanly");
    }

    // Airborne wall-clip prevention: full-height wall blocks horizontal advance while gravity still lands safely.
    {
        Vec3 pos = { 0.0f, 0.0f, 0.0f };
        Vec3 vel = { 0.0f, 7.6f, 0.0f };
        bool airborne = true;
        bool landed = false;
        float maxY = 0.0f;
        for (int tick = 0; tick < 40; ++tick) {
            auto step = integrateBotMotion(pos, vel, airborne, 0.0f, 5.0f, 0.033f, true, true, 0.0f, true, 0.0f);
            pos = step.pos; vel = step.vel; airborne = step.airborne;
            if (pos.y > maxY) maxY = pos.y;
            if (!airborne && fabsf(pos.y) < 0.01f) { landed = true; break; }
        }
        check(landed && maxY > 1.2f && fabsf(pos.z) < 0.001f, "airborne wall blocks Z advance while gravity lands cleanly at y=0");
    }

    // Grounded step-up >1.20m rejected without moving horizontally.
    {
        auto step = integrateBotMotion({0,0,0}, {0,0,0}, false, 5.0f, 0.0f, 0.033f, false, true, 1.50f, true, 0.0f);
        check(!step.horizontalAccepted && !step.airborne && fabsf(step.pos.x) < 0.001f, "grounded bot cannot warp up 1.50m ledge");
    }

    // Coin scene 0 has a native spawn 7.8m above the lower floor: the 5m
    // ground probe initially sees nothing. It must fall and resume walking.
    {
        Vec3 pos = {-0.1f, 7.8f, 18.8f}, vel = {};
        bool airborne = false, fell = false, landed = false;
        for (int tick = 0; tick < 100; ++tick) {
            bool seesFloor = pos.y + vel.y * 0.033f <= 5.0f;
            auto step = integrateBotMotion(pos, vel, airborne, 3.3f, 0, 0.033f,
                                           false, seesFloor, 0, seesFloor, 0);
            pos = step.pos; vel = step.vel; airborne = step.airborne;
            if (pos.y < 7.7f) fell = true;
            if (fell && !airborne && fabsf(pos.y) < 0.01f) landed = true;
        }
        check(fell && landed && pos.x > 3.0f, "unsupported elevated native spawn falls, lands and keeps walking");
        auto edge = integrateBotMotion({0,0,0}, {}, false, 3.3f, 0, 0.033f,
                                       false, false, 0, true, 0);
        check(!edge.airborne && edge.pos.x == 0 && edge.pos.y == 0,
              "supported bot still refuses to walk off an unprobed ledge");
    }

    // Fifteen teammates must fit near a player without using the player's
    // footprint or stacking on an earlier teammate, even beside a wall.
    for (bool wall : {false, true}) {
        Vec3 anchor = {20, 39, -40};
        std::vector<Vec3> occupied = {anchor};
        for (int seat = 1; seat < 16; ++seat) {
            Vec3 selected = {};
            bool found = findTeammateSpawn(anchor, seat, selected, [&](Vec3& candidate) {
                if (wall && candidate.x < anchor.x) return false;
                for (const auto& other : occupied) if (spawnBodiesOverlap(candidate, other)) return false;
                return true;
            });
            check(found, "full PVE team fits around the human within a bounded local spawn search");
            check(dist3(anchor, selected) <= 7.0f && selected.y == anchor.y,
                  "teammate spawn stays near the human and on the same floor");
            for (const auto& other : occupied)
                check(!spawnBodiesOverlap(selected, other), "teammate spawn never overlaps a human or another teammate");
            occupied.push_back(selected);
        }
        Vec3 unchanged = {100, 20, -80};
        bool found = findTeammateSpawn(anchor, 1, unchanged, [](Vec3&) { return false; });
        check(!found && unchanged.x == 100 && unchanged.y == 20 && unchanged.z == -80,
              "fully obstructed spawn keeps the native fallback instead of forcing an overlap");
    }

    // PVE focus-fire scoring: damaged and lower-ID visible NPCs beat full-HP later NPCs.
    {
        check(evaluatePveNpcScore(15.0f, false, 100, 0, 17.0f, -1) <= -1e8f, "PVE score rejects no-LOS NPC");
        check(evaluatePveNpcScore(15.0f, true, 0, 0, 17.0f, -1) <= -1e8f, "PVE score rejects dead NPC");
        float lowHp = evaluatePveNpcScore(18.0f, true, 150, 5, 17.0f, -1);
        float highHp = evaluatePveNpcScore(18.0f, true, 1800, 5, 17.0f, -1);
        check(lowHp > highHp + 50.0f, "PVE score strongly prioritizes finishing low-HP NPC");
        float firstId = evaluatePveNpcScore(18.0f, true, 1800, 0, 17.0f, -1);
        float laterId = evaluatePveNpcScore(18.0f, true, 1800, 10, 17.0f, -1);
        check(firstId > laterId + 10.0f, "PVE score converges teammates onto lower-ID focus NPC");
        float locked = evaluatePveNpcScore(18.0f, true, 1800, 10, 17.0f, 10);
        check(locked > laterId + 14.0f, "PVE score keeps locked-target hysteresis");
    }

    // Zodiac native portal routing (1-hop Hub -> Palace, 2-hop Palace A -> Hub -> Palace B).
    {
        const PortalLink zodiacPortals[] = {
            {{-38.1f, 38.5f, -22.06f}, {-1.8f, 1.35f, 227.4f}},  // 0: to_Aries
            {{-32.6f, 38.5f, -22.04f}, {75.7f, 1.35f, 197.0f}},  // 1: to_Taurus
            {{-1.8f, 1.35f, 227.4f},   {-38.1f, 38.5f, -22.06f}},// 2: Aries -> Hub
            {{75.7f, 1.35f, 197.0f},   {-32.6f, 38.5f, -22.04f}},// 3: Taurus -> Hub
        };
        Vec3 hubPos = {-26.73f, 39.25f, -40.72f};
        Vec3 ariesNpc = {-4.5f, 0.0f, 215.05f};
        Vec3 taurusNpc = {69.1f, 0.0f, 185.0f};
        check(choosePortalForGoal(hubPos, {-29.4f, 39.8f, -39.6f}, zodiacPortals, 4) == -1,
              "same-island goal does not use a portal");
        check(choosePortalForGoal(hubPos, ariesNpc, zodiacPortals, 4) == 0,
              "Athena hub routes 1-hop via to_Aries for Aries NPC");
        check(choosePortalForGoal(hubPos, taurusNpc, zodiacPortals, 4) == 1,
              "Athena hub routes 1-hop via to_Taurus for Taurus NPC");
        check(choosePortalForGoal(ariesNpc, taurusNpc, zodiacPortals, 4) == 2,
              "Aries palace routes 2-hop back through hub toward Taurus NPC");
        check(choosePortalForGoal(hubPos, ariesNpc, nullptr, 0) == -1,
              "empty portal list returns -1");

        // Objective selection across hub-idle, same-island cover advance, and engaged human.
        Vec3 goal = {}; bool combatAdvance = false;
        Vec3 humansIdle[] = {hubPos};
        Vec3 towers[] = {{-29.4f, 39.8f, -39.6f}};
        check(selectPveObjectiveGoal(hubPos, humansIdle, 1, nullptr, 0, towers, 1, goal, combatAdvance) &&
              !combatAdvance && dist3(goal, hubPos) < 0.01f,
              "no active NPCs keeps teammates escorting the human");
        check(selectPveObjectiveGoal(hubPos, nullptr, 0, nullptr, 0, towers, 1, goal, combatAdvance) &&
              !combatAdvance && dist3(goal, towers[0]) < 0.01f,
              "no living humans and no NPCs defends surviving tower");
        Vec3 remoteNpcs[] = {ariesNpc};
        check(selectPveObjectiveGoal(hubPos, humansIdle, 1, remoteNpcs, 1, towers, 1, goal, combatAdvance) &&
              combatAdvance && dist3(goal, ariesNpc) < 0.01f,
              "idle hub human with remote palace NPC sends teammates toward the attacked palace");
        Vec3 humansInTaurus[] = {{74.0f, 1.35f, 195.0f}};
        Vec3 bothPalaceNpcs[] = {ariesNpc, taurusNpc};
        check(selectPveObjectiveGoal(hubPos, humansInTaurus, 1, bothPalaceNpcs, 2, towers, 1, goal, combatAdvance) &&
              !combatAdvance && dist3(goal, humansInTaurus[0]) < 0.01f,
              "human actively fighting in Taurus pulls hub teammates to support the human");
        check(selectPveObjectiveGoal({-2.0f, 1.35f, 226.0f}, humansIdle, 1, bothPalaceNpcs, 2, towers, 1, goal, combatAdvance) &&
              combatAdvance && dist3(goal, ariesNpc) < 0.01f,
              "same-island NPC behind cover triggers direct combat advance");
    }

    // Full 33-portal Zodiac (12golden.scn) multi-hop, vertical Pisces 3-hop, Sagittarius
    // sub-island, Capricorn 146m bridge vs Aquarius void, Sky City portals, and Pisces_top trigger.
    {
        // Exact measured coordinates from offline_dev/resources/data/12golden.scn
        const PortalLink p33[33] = {
            {{-38.10f, 38.50f, -22.06f}, {  -1.80f,  1.35f, 227.40f}}, //  0 to_Aries
            {{-32.60f, 38.50f, -22.04f}, {  75.70f,  1.35f, 197.00f}}, //  1 to_Taurus
            {{-26.70f, 38.50f, -22.06f}, { 150.00f,  1.35f, 160.60f}}, //  2 to_Gemini
            {{-20.85f, 38.50f, -22.05f}, { 239.40f,  6.80f,  94.00f}}, //  3 to_Cancer
            {{-10.20f, 38.50f, -41.70f}, { 249.70f,  2.15f, -69.00f}}, //  4 to_Leo
            {{-13.00f, 38.50f, -46.60f}, { 242.32f,  1.35f,-151.72f}}, //  5 to_Virgo
            {{-16.20f, 38.50f, -52.00f}, { 179.60f,  2.15f,-208.70f}}, //  6 to_Libra
            {{-19.00f, 38.50f, -57.00f}, {  94.80f,  1.35f,-277.00f}}, //  7 to_Scorpio
            {{-41.44f, 38.50f, -56.03f}, {  -4.90f, 22.45f,-234.60f}}, //  8 to_Sagittarius
            {{ -2.54f, 21.55f,-231.18f}, {  13.49f, 18.82f,-223.62f}}, //  9 tele_pink1
            {{ 14.99f, 18.82f,-222.82f}, {  -3.34f, 21.55f,-231.58f}}, // 10 tele_pink2
            {{ -9.53f, 21.55f,-234.63f}, { -25.22f, 18.82f,-224.10f}}, // 11 tele_orange1
            {{-25.22f, 18.82f,-224.10f}, {  -8.73f, 21.55f,-234.63f}}, // 12 tele_orange2
            {{ -2.98f, 21.55f,-238.89f}, {  -5.00f, 18.82f,-258.42f}}, // 13 tele_blue1
            {{ -5.00f, 18.82f,-258.42f}, {  -3.28f, 21.55f,-237.59f}}, // 14 tele_blue2
            {{-44.50f, 38.50f, -50.90f}, {-200.00f, 12.60f,-279.75f}}, // 15 to_Capricorn
            {{-47.40f, 38.50f, -45.70f}, {-210.55f,  7.50f, -42.00f}}, // 16 to_Aquarius
            {{-50.50f, 38.50f, -40.90f}, {-156.98f, 56.20f, 189.89f}}, // 17 to_Pisces
            {{-122.13f, 21.53f, 180.05f}, {-122.13f, 69.53f, 180.05f}}, // 18 tele_Pisces1
            {{-169.19f, 20.70f, 229.91f}, {-169.19f, 69.53f, 229.91f}}, // 19 tele_Pisces2
            {{-188.20f, 21.53f, 159.05f}, {-188.20f, 69.53f, 159.05f}}, // 20 tele_Pisces3
            {{  -1.80f,  1.35f, 227.40f}, { -38.10f, 38.50f, -22.06f}}, // 21 Aries
            {{  75.70f,  1.35f, 197.00f}, { -32.60f, 38.50f, -22.04f}}, // 22 Taurus
            {{ 150.00f,  1.35f, 160.60f}, { -26.70f, 38.50f, -22.06f}}, // 23 Gemini
            {{ 239.40f,  6.80f,  94.00f}, { -20.85f, 38.50f, -22.05f}}, // 24 Cancer
            {{ 249.70f,  2.15f, -69.00f}, { -10.20f, 38.50f, -41.70f}}, // 25 Leo
            {{ 242.32f,  1.35f,-151.72f}, { -13.00f, 38.50f, -46.60f}}, // 26 Virgo
            {{ 179.60f,  2.15f,-208.70f}, { -16.20f, 38.50f, -52.00f}}, // 27 Libra
            {{  94.80f,  1.35f,-277.00f}, { -19.00f, 38.50f, -57.00f}}, // 28 Scorpio
            {{  -4.90f, 22.45f,-234.60f}, { -41.44f, 38.50f, -56.03f}}, // 29 Sagittarius
            {{-200.00f, 12.60f,-279.75f}, { -44.50f, 38.50f, -50.90f}}, // 30 Capricorn
            {{-210.55f,  7.50f, -42.00f}, { -47.40f, 38.50f, -45.70f}}, // 31 Aquarius
            {{-156.98f, 56.20f, 189.89f}, { -50.50f, 38.50f, -40.90f}}, // 32 Pisces_top
        };

        // True island membership matching 12golden.scn's floating island geometry
        // (separated by empty sky voids) plus asymmetric vertical walkability.
        auto islandId = [](const Vec3& v) -> int {
            if (v.x > -75 && v.x < 10 && v.z > -75 && v.z < -5) return 0; // Hub
            if (v.x > -45 && v.x < 25 && v.z > 180) return 1; // Aries
            if (v.x >= 25 && v.x < 105 && v.z > 155) return 2; // Taurus
            if (v.x >= 105 && v.x < 195 && v.z > 115) return 3; // Gemini
            if (v.x >= 195 && v.z > 30 && v.z <= 125) return 4; // Cancer
            if (v.x >= 210 && v.z > -115 && v.z <= -15) return 5; // Leo
            if (v.x >= 215 && v.z > -185 && v.z <= -115) return 6; // Virgo
            if (v.x >= 145 && v.x < 220 && v.z <= -185) return 7; // Libra
            if (v.x >= 55 && v.x < 135 && v.z <= -215) return 8; // Scorpio
            if (v.x >= -40 && v.x < 35 && v.z <= -205) { // Sagittarius sub-islands
                if (v.x > 6.0f && v.y > 15.0f) return 91; // pink balcony
                if (v.x < -16.0f && v.y > 15.0f) return 92; // orange balcony
                if (v.z < -248.0f && v.y > 15.0f) return 93; // blue balcony
                return 9; // Sagittarius central
            }
            if (v.x < -160 && v.z <= -110) return 10; // Capricorn (including 146m bridge!)
            if (v.x < -160 && v.z > -70 && v.z < 40) return 11; // Aquarius
            if (v.x < -100 && v.z > 130) return 12; // Pisces
            return -1;
        };
        auto zodiacWalk = [&](const Vec3& a, const Vec3& b, bool isToGoal) -> bool {
            if (islandId(a) < 0 || islandId(a) != islandId(b)) return false;
            return portalWalkReachable(a, b, 165.0f, 18.5f, isToGoal ? 42.0f : 22.0f);
        };

        // 1-hop Hub -> every one of the 12 palaces (including Capricorn 146m far end & lower Pisces).
        const Vec3 hub = {-26.73f, 39.25f, -40.72f};
        const struct { Vec3 target; int expectedHubPortal; const char* name; } palaceCases[12] = {
            {{-22.9f,  0.0f,  209.1f},  0, "Hub->Aries"},
            {{ 54.7f,  0.0f,  177.6f},  1, "Hub->Taurus"},
            {{170.9f,  0.0f,  147.3f},  2, "Hub->Gemini"},
            {{244.5f,  0.0f,   65.7f},  3, "Hub->Cancer"},
            {{240.9f,  0.7f,  -42.7f},  4, "Hub->Leo"},
            {{235.8f,  0.0f, -140.6f},  5, "Hub->Virgo"},
            {{204.0f,  3.2f, -231.8f},  6, "Hub->Libra"},
            {{ 94.5f, 15.6f, -252.5f},  7, "Hub->Scorpio high path0802"},
            {{ -9.6f,  4.8f, -230.5f},  8, "Hub->Sagittarius tower"},
            {{-200.1f, 0.0f, -133.5f}, 15, "Hub->Capricorn 146m far path1001"},
            {{-248.7f, 2.3f,   13.9f}, 16, "Hub->Aquarius path1101"},
            {{-132.0f,20.0f,  190.3f}, 17, "Hub->Pisces lower path1201"},
        };
        for (const auto& pc : palaceCases) {
            int chosen = choosePortalForGoalEx(hub, pc.target, p33, 33, zodiacWalk);
            check(chosen == pc.expectedHubPortal, pc.name);
        }

        // Adjacent-palace voids must NEVER short-circuit direct walk; Capricorn solid bridge MUST!
        check(choosePortalForGoalEx({245.2f, 0.0f, -92.4f}, {235.8f, 0.0f, -140.6f}, p33, 33, zodiacWalk) == 25,
              "Leo->Virgo (49.1m across void) routes through Leo return portal");
        check(choosePortalForGoalEx({69.1f, 0.0f, 185.0f}, {128.4f, 0.0f, 147.5f}, p33, 33, zodiacWalk) == 22,
              "Taurus->Gemini (57.7m across void) routes through Taurus return portal");
        check(choosePortalForGoalEx({-200.0f, 12.6f, -279.75f}, {-200.1f, 0.0f, -133.5f}, p33, 33, zodiacWalk) == -1,
              "Capricorn portal -> Capricorn path1001 (146m solid bridge) walks directly");
        check(choosePortalForGoalEx({-200.1f, 0.0f, -133.5f}, {-210.55f, 7.5f, -42.0f}, p33, 33, zodiacWalk) == 30,
              "Capricorn path1001 -> Aquarius (92m void) walks back to Capricorn return portal");

        // 3-hop Lower Pisces exit: path1201 (y=20) -> tele_Pisces1 (y=21->69.53) -> Pisces_top (y=56.2) -> Hub -> Aries!
        const Vec3 lowerPisces = {-132.0f, 20.0f, 190.3f};
        const Vec3 ariesTarget = {-22.9f, 0.0f, 209.1f};
        check(choosePortalForGoalEx(lowerPisces, ariesTarget, p33, 33, zodiacWalk) == 18,
              "Lower Pisces 3-hop step 1 picks nearest elevator tele_Pisces1");
        check(choosePortalForGoalEx({-122.13f, 69.53f, 180.05f}, ariesTarget, p33, 33, zodiacWalk) == 32,
              "Lower Pisces 3-hop step 2 drops from 69.53m to Pisces_top (56.2m)");

        // Sagittarius outer pink balcony -> return to central -> Hub -> Virgo!
        check(choosePortalForGoalEx({13.49f, 18.82f, -223.62f}, {235.8f, 0.0f, -140.6f}, p33, 33, zodiacWalk) == 10,
              "Sagittarius pink balcony routes via tele_pink2 back to central platform");

        // Anti-ping-pong & blocked portal fallback.
        const Vec3 recentHubSrc = p33[0].source;
        check(choosePortalForGoalEx({-1.80f, 1.35f, 227.40f}, {69.1f, 0.0f, 185.0f}, p33, 33, zodiacWalk, 65.0f, -1, &recentHubSrc) == -1,
              "anti-ping-pong suppresses immediate reverse portal back to recentReturnDest");
        check(choosePortalForGoalEx(lowerPisces, ariesTarget, p33, 33, zodiacWalk, 65.0f, 18) == 19 ||
              choosePortalForGoalEx(lowerPisces, ariesTarget, p33, 33, zodiacWalk, 65.0f, 18) == 20,
              "blacklisted tele_Pisces1 falls back cleanly to tele_Pisces2/3");

        // Sky City cross-wing portals: West->East (98m) uses teleport1, West->North (63.5m) walks directly.
        const PortalLink skyPortals[2] = {
            {{-43.62f, 10.0f, -28.8f}, { 43.62f, 10.0f, -28.8f}},
            {{ 43.62f, 10.0f, -28.8f}, {-43.62f, 10.0f, -28.8f}},
        };
        auto skyWalk = [](const Vec3& a, const Vec3& b, bool) {
            return portalWalkReachable(a, b, 120.0f, 12.0f, 16.0f);
        };
        check(choosePortalForGoalEx({-49.0f, 8.97f, 5.35f}, {49.0f, 8.97f, 5.35f}, skyPortals, 2, skyWalk) == 0,
              "Sky City West->East (98m) uses teleport1");
        check(choosePortalForGoalEx({-49.0f, 8.97f, 5.35f}, {0.0f, 8.96f, -35.0f}, skyPortals, 2, skyWalk) == -1,
              "Sky City West->North (63.5m) walks directly without portal");

        // Retail StartTeleport trigger volume at Pisces_top (portal y=56.20 vs floor y=54.71, dy=1.49m).
        const Vec3 piscesPortal = {-156.98f, 56.20f, 189.89f};
        check(isWithinPortalTriggerVolume({-156.98f, 54.71f, 189.89f}, piscesPortal),
              "Pisces_top center (dy=1.49m, d2=2.22 < 3.0) triggers retail StartTeleport");
        check(isWithinPortalTriggerVolume({-156.40f, 54.71f, 190.30f}, piscesPortal),
              "Pisces_top offset (r=0.71m, dy=1.49m, d2=2.72 < 3.0) triggers retail StartTeleport");
        check(!isWithinPortalTriggerVolume({-155.70f, 54.71f, 191.10f}, piscesPortal),
              "Pisces_top far point (d2=5.32 > 3.0) does not falsely trigger StartTeleport");
    }

    // Tiered spawn dispersion in narrow corridors, sloped ramps, and crowded platforms.
    {
        // Narrow 2.4m-wide corridor (x in [-1.2, +1.2], open along z): all 15 bots fit via tiers.
        Vec3 anchor = {0.0f, 0.0f, 0.0f};
        std::vector<Vec3> occ = {anchor};
        static constexpr float kSep[3] = { kSpawnBodySeparation, 1.35f, 1.00f };
        int usedTiers[3] = {0, 0, 0};
        for (int seat = 1; seat < 16; ++seat) {
            Vec3 pos = {};
            int tier = -1;
            bool ok = findTeammateSpawnTiered(anchor, seat, pos, [&](Vec3& cand, int t) {
                if (fabsf(cand.x - anchor.x) > 1.2f) return false;
                for (const auto& o : occ) if (spawnBodiesOverlapWithSeparation(cand, o, kSep[t])) return false;
                return true;
            }, &tier);
            check(ok && tier >= 0 && tier < 3, "narrow 2.4m corridor fits all 15 teammates across tiers");
            ++usedTiers[tier];
            for (const auto& o : occ) check(!spawnBodiesOverlapWithSeparation(pos, o, kSep[tier]), "narrow corridor zero overlap");
            occ.push_back(pos);
        }
        check(usedTiers[1] + usedTiers[2] > 0, "narrow corridor genuinely escalates into Tier 1/2");

        // Tight crowded circular platform (radius 5.4m): all 15 bots fit without overlap.
        std::vector<Vec3> occPlat = {anchor};
        for (int seat = 1; seat < 16; ++seat) {
            Vec3 pos = {};
            int tier = -1;
            bool ok = findTeammateSpawnTiered(anchor, seat, pos, [&](Vec3& cand, int t) {
                if (distXZ(cand, anchor) > 5.4f) return false;
                for (const auto& o : occPlat) if (spawnBodiesOverlapWithSeparation(cand, o, kSep[t])) return false;
                return true;
            }, &tier);
            check(ok && tier >= 0 && tier < 3, "crowded 5.4m platform fits all 15 teammates without overlap");
            occPlat.push_back(pos);
        }

        // Sloped 44-degree staircase (y = 0.96 * z): Tier 0 maxDy=1.1 fails far steps, Tier 1/2 succeed.
        std::vector<Vec3> occRamp = {anchor};
        static constexpr float kMaxDy[3] = { 1.1f, 2.6f, 3.8f };
        for (int seat = 1; seat < 16; ++seat) {
            Vec3 pos = {};
            int tier = -1;
            bool ok = findTeammateSpawnTiered(anchor, seat, pos, [&](Vec3& cand, int t) {
                if (fabsf(cand.x) > 2.2f) return false;
                cand.y = anchor.y + cand.z * 0.96f;
                if (fabsf(cand.y - anchor.y) > kMaxDy[t]) return false;
                for (const auto& o : occRamp) if (spawnBodiesOverlapWithSeparation(cand, o, kSep[t])) return false;
                return true;
            }, &tier);
            check(ok, "44-degree staircase fits teammates using progressive vertical tier tolerances");
            occRamp.push_back(pos);
        }
    }

    // Tower threat scoring, multi-palace defense splitting, and native pickup kind predicates.
    {
        check(isPveAmmoPickupKind(2) && isPveAmmoPickupKind(8) && isPveAmmoPickupKind(17) && !isPveAmmoPickupKind(0),
              "PVE ammo pickup kinds match retail 0x2BB20 (2, 8, 17)");
        check(isPveHealthPickupKind(0) && !isPveHealthPickupKind(2),
              "PVE health pickup kind matches retail 0x2BCBB (0)");

        const PveTowerInfo towers[2] = {
            {{-4.5f, 0.0f, 215.05f}, 1000, 1000}, // Aries full HP
            {{69.1f, 0.0f, 185.00f},  350, 1000}, // Taurus damaged (<50% HP)
        };
        float fullBonus = computePveTowerThreatBonus({-4.5f, 0.0f, 210.0f}, towers, 2);
        float dmgBonus  = computePveTowerThreatBonus({69.1f, 0.0f, 180.0f}, towers, 2);
        check(dmgBonus > fullBonus + 10.0f, "damaged tower under attack receives higher threat bonus");

        // Two simultaneously attacked palaces split 15 teammates (~2/3 primary, ~1/3 secondary).
        const Vec3 hub = {-26.73f, 39.25f, -40.72f};
        const Vec3 npcs[2] = { {-4.5f, 0.0f, 210.0f}, {69.1f, 0.0f, 180.0f} };
        auto sameIsl = [](const Vec3& a, const Vec3& b) { return dist3(a, b) < 40.0f; };
        int toTaurus = 0, toAries = 0;
        for (int seat = 1; seat < 16; ++seat) {
            Vec3 g = {}; bool adv = false;
            check(selectPveObjectiveGoalEx(hub, seat, &hub, 1, npcs, 2, towers, 2, sameIsl, g, adv) && adv,
                  "multi-front defense selects valid palace objective");
            if (dist3(g, npcs[1]) < 1.0f) ++toTaurus;
            else if (dist3(g, npcs[0]) < 1.0f) ++toAries;
        }
        check(toTaurus >= 9 && toAries >= 4, "multi-palace defense sends majority to damaged tower and reinforces second front");
    }

    // Native Patrix paper-glide crossing for Cancer moat (7.8m) & Pisces elevator (36.2m).
    {
        // Cancer: jump-glide from z=86.0 (y=5.44) across 6.5m moat onto Cancer portal pillar (z=94.0, y=5.65).
        Vec3 pos = {239.4f, 5.44f, 86.0f}, vel = {0.0f, 7.6f, 0.0f};
        const Vec3 target = {239.4f, 6.80f, 94.0f};
        bool landedOnPillar = false;
        for (int tick = 0; tick < 120; ++tick) {
            const bool overPillar = (pos.z + 3.7f * 0.033f) >= 93.0f && (pos.z + 3.7f * 0.033f) <= 95.0f;
            auto step = integrateBotGlide(pos, vel, target, 0.0f, 3.7f, 0.033f,
                                          false, overPillar, overPillar ? 5.65f : 0.0f, false, 0.0f);
            pos = step.pos; vel = step.vel;
            if (!step.airborne) {
                landedOnPillar = overPillar && isWithinPortalTriggerVolume(pos, target);
                break;
            }
        }
        check(landedOnPillar, "paper-glide crosses Cancer 6.5m moat and lands inside Cancer portal trigger volume");

        // Pisces: glide 36.2m from tele_Pisces1 landing (y=69.53) onto Pisces_top (y=54.81).
        Vec3 pPos = {-122.13f, 69.53f, 180.05f}, pVel = {0.0f, 1.0f, 0.0f};
        const Vec3 pTop = {-156.98f, 56.20f, 189.89f};
        bool landedOnPiscesTop = false;
        for (int tick = 0; tick < 400; ++tick) {
            float dx = pTop.x - pPos.x, dz = pTop.z - pPos.z;
            float hd = sqrtf(dx * dx + dz * dz);
            float vx = hd > 0.1f ? (dx / hd) * 3.7f : 0.0f;
            float vz = hd > 0.1f ? (dz / hd) * 3.7f : 0.0f;
            const bool overTop = distXZ({pPos.x + vx * 0.033f, pPos.y, pPos.z + vz * 0.033f}, pTop) <= 4.5f;
            auto step = integrateBotGlide(pPos, pVel, pTop, vx, vz, 0.033f,
                                          false, overTop, overTop ? 54.81f : 20.0f, false, 20.0f);
            pPos = step.pos; pVel = step.vel;
            if (!step.airborne) {
                landedOnPiscesTop = overTop && distXZ(pPos, pTop) <= 4.5f && fabsf(pPos.y - 54.81f) < 0.05f;
                break;
            }
        }
        check(landedOnPiscesTop, "paper-glide crosses 36.2m from tele_Pisces1 landing onto Pisces_top platform");

        // Wall collision during glide still blocks horizontal penetration.
        auto blocked = integrateBotGlide({0, 10, 0}, {0, -1, 0}, {0, 10, 10}, 0, 3.7f, 0.033f, true, false, 0, false, 0);
        check(!blocked.horizontalAccepted && fabsf(blocked.pos.z) < 0.001f, "paper-glide respects airborne wall collision");
    }
}

static int collisionCalls=0;
static void __fastcall testCollision(void*,void*,void*,DWORD,float){++collisionCalls;}
static float* __fastcall testNodePosition(BYTE* node,void*,float* out){memcpy(out,node+0x48,12);return out;}
static void testMovementRegression(){
    using namespace reborn::bots;
    const auto payload=packMoveSyncPayload(1,2,3,3.3f,7.6f,-2.0f,-15,-90,true);
    check(fabsf(payload.unitVel[0]-.066f)<.00001f && fabsf(payload.unitVel[1]-.152f)<.00001f,
          "bot velocity uses native 1/50 world scale including jumps");
    check(payload.charRot[0]==0 && payload.charRot[1]==270 && payload.camRot[0]==-15,
          "native character/camera rotations remain in their own fields");
    check(payload.unitAccel[0]==0 && payload.unitAccel[1]==-.4f && payload.unitAccel[2]==0,
          "bot gravity is scaled exactly once");
    for(auto kind:{WeaponArchetype::Rifle,WeaponArchetype::Smg,WeaponArchetype::Shotgun,WeaponArchetype::Sniper,WeaponArchetype::Pistol})
        check(archetypeTuning(kind).moveSpeed>=3.0f && archetypeTuning(kind).moveSpeed<=3.75f,
              "armed bot speeds stay within native human movement envelope");
    BYTE* module=(BYTE*)VirtualAlloc(nullptr,0xC8000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    check(module!=nullptr,"allocate native OnMove trampoline test");
    const BYTE original[]={0x83,0xEC,0x44,0x53,0x56,0x5E,0x5B,0x83,0xC4,0x44,0xC2,0x0C,0x00};
    memcpy(module+0xC7EE0,original,sizeof(original));
    alignas(4) BYTE manager[128]={},system[0xE90]={},player[0x200]={},unit[0x300]={};
    alignas(4) BYTE movement[0x130]={},node[0x100]={},collider[16]={},humanCollider[16]={},human[0x200]={},humanUnit[0x300]={};
    void* nodeTable[32]={};nodeTable[116/4]=(void*)testNodePosition;
    void* colliderTable[32]={};colliderTable[3]=(void*)testCollision;
    *(void***)node=nodeTable;*(void***)collider=colliderTable;*(void***)humanCollider=colliderTable;
    *(BYTE**)(manager+28)=human;*(BYTE**)(human+172)=humanUnit;*(BYTE**)(humanUnit+8)=humanCollider;
    *(BYTE**)(manager+32)=player;*(BYTE**)(system+0xE80)=manager;*(BYTE**)(player+172)=unit;
    *(BYTE**)(player+0x34)=movement;*(BYTE**)(unit+4)=node;*(BYTE**)(unit+8)=collider;
    reborn::BotVisibleMotionFix fix;
    check(fix.install(module,manager,2,nullptr),"install byte-verified native bot motion hook");
    check(*(void***)humanCollider==colliderTable && *(void***)collider!=colliderTable,
          "only remote bot visual collider is isolated from authority/human physics");
    using Animate=void (__thiscall*)(void*,void*,DWORD,float);
    ((Animate)(*(void***)collider)[3])(collider,node,0,.006f);
    check(collisionCalls==0,"duplicate remote collision cannot fight authority wall pose");
    alignas(4) BYTE command[160]={};command[16]=1;*(float*)(command+20)=1;*(float*)(command+44)=.066f;
    command[80]=12;*(float*)(movement+0xD0)=12.0f/255.0f;
    using Move=void (__thiscall*)(void*,void*,int,int);
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xA0)==0 && fabsf(*(float*)(movement+0xB8)-.08f)<.00001f,
          "real x86 detour reconciles small errors as bounded native velocity");
    check(*(float*)(movement+0xD0)==0.15f,
          "host visible bots cover a loaded 100 ms AI tick with bounded prediction");
    *(float*)(movement+0xA0)=123;command[19]=1;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xA0)==123,"explicit respawn/relocation bypasses smoothing");
    command[19]=0;command[16]=0;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xA0)==123,"human movement packets retain native behavior");
    command[16]=1;*(float*)(command+20)=30;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xA0)==123,"large native relocations bypass error correction");
    fix.restore();
    check(memcmp(module+0xC7EE0,original,sizeof(original))==0 && *(void***)collider==colliderTable,
          "restore releases detour and collider vtable clones");
    ((Animate)(*(void***)collider)[3])(collider,node,0,.006f);
    check(collisionCalls==1,"original collider method is callable after restore");
    check(fix.install(module,manager,2,nullptr,true),
          "install guest snapshot prediction through actual x86 hook");
    command[16]=1;command[19]=0;*(float*)(command+20)=1;
    *(float*)(movement+0xD0)=12.0f/255.0f;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xD0)==0.15f && fabsf(*(float*)(movement+0xB8)-.08f)<.00001f,
          "LAN prediction covers coalesced snapshots without raising velocity cap");
    command[80]=0;*(float*)(command+44)=0;*(float*)(command+20)=.02f;
    *(float*)(movement+0xD0)=0;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xD0)==0.15f && *(float*)(movement+0xB8)>0,
          "zero-velocity stop snapshot finishes its residual correction");
    *(float*)(command+20)=0;*(float*)(movement+0xD0)=0;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xD0)==0 && *(float*)(movement+0xB8)==0,
          "already synchronized stationary bot does not gain prediction or drift");
    command[16]=0;command[80]=12;*(float*)(movement+0xD0)=12.0f/255.0f;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xD0)==12.0f/255.0f,
          "guest repair leaves human prediction unchanged");
    command[16]=1;command[19]=1;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xD0)==12.0f/255.0f,
          "guest respawn teleport retains native prediction");
    command[19]=0;*(int*)(unit+128)=2;
    ((Move)(module+0xC7EE0))(system,command,0,0);
    check(*(float*)(movement+0xD0)==12.0f/255.0f,
          "dead bots do not receive guest extrapolation");
    *(int*)(unit+128)=0;fix.restore();
    module[0xC7EE0]=0x90;
    check(!fix.install(module,manager,2,nullptr) && *(void***)collider==colliderTable,
          "signature mismatch leaves native code and collider unchanged");
    VirtualFree(module,0,MEM_RELEASE);
}

static void testNonFiniteSafety() {
    using namespace reborn::bots;
    const float kNan = std::numeric_limits<float>::quiet_NaN();
    const float kInf = std::numeric_limits<float>::infinity();
    check(wrapAngleDeg(kNan) == 0.0f, "wrapAngleDeg returns 0 on NaN without looping");
    check(wrapAngleDeg(kInf) == 0.0f, "wrapAngleDeg returns 0 on +Inf without looping");
    check(wrapAngleDeg(-kInf) == 0.0f, "wrapAngleDeg returns 0 on -Inf without looping");
    float hugePos = wrapAngleDeg(1e9f);
    float hugeNeg = wrapAngleDeg(-1e9f);
    check(isfinite(hugePos) && hugePos >= -180.0f && hugePos <= 180.0f, "wrapAngleDeg handles +1e9 in O(1)");
    check(isfinite(hugeNeg) && hugeNeg >= -180.0f && hugeNeg <= 180.0f, "wrapAngleDeg handles -1e9 in O(1)");
    check(fabsf(wrapAngleDeg(540.0f) - 180.0f) < 0.01f || fabsf(wrapAngleDeg(540.0f) + 180.0f) < 0.01f, "wrapAngleDeg wraps 540 deg");
    check(fabsf(wrapAngleDeg(-540.0f) + 180.0f) < 0.01f || fabsf(wrapAngleDeg(-540.0f) - 180.0f) < 0.01f, "wrapAngleDeg wraps -540 deg");

    Vec3 okPos = { 10.0f, 5.0f, 10.0f };
    Vec3 badPos = { kNan, 5.0f, 10.0f };
    Vec3 vel = { 1.0f, 2.0f, 3.0f };
    MotionStepResult r1 = integrateBotGlide(badPos, vel, okPos, 1.0f, 1.0f, 0.033f, false, false, 0.0f, false, 0.0f);
    check(!r1.horizontalAccepted && r1.vel.x == 0.0f && r1.vel.y == 0.0f && r1.vel.z == 0.0f, "integrateBotGlide rejects NaN pos safely");
    MotionStepResult r2 = integrateBotGlide(okPos, vel, okPos, kInf, 1.0f, 0.033f, false, false, 0.0f, false, 0.0f);
    check(!r2.horizontalAccepted && r2.vel.x == 0.0f && r2.vel.y == 0.0f, "integrateBotGlide rejects Inf velocity safely");
    MotionStepResult r3 = integrateBotGlide(okPos, vel, okPos, 1.0f, 1.0f, 0.0f, false, false, 0.0f, false, 0.0f);
    check(!r3.horizontalAccepted && r3.vel.x == 0.0f && r3.vel.y == 0.0f, "integrateBotGlide rejects zero dt safely");
}

static void testHumanSpawnSnapAlignment() {
    using namespace reborn::bots;
    HumanSpawnSnapPacket pkt = {};
    pkt.seat = 1;
    pkt.flags = 0;
    pkt.pos[0] = 25.13f; pkt.pos[1] = 0.0f; pkt.pos[2] = 10.0f;
    pkt.pitchDeg = -5.0f; pkt.yawDeg = 90.0f;

    HumanSpawnSnapPacket decoded = {};
    check(decodeHumanSpawnSnap((const BYTE*)&pkt, sizeof(pkt), 0x3u, decoded) &&
          decoded.seat == 1 && fabsf(decoded.pos[0] - 25.13f) < 0.001f && fabsf(decoded.yawDeg - 90.0f) < 0.001f,
          "decodeHumanSpawnSnap accepts valid human packet");
    check(!decodeHumanSpawnSnap((const BYTE*)&pkt, sizeof(pkt) - 1, 0x3u, decoded),
          "decodeHumanSpawnSnap rejects truncated packet");
    check(!decodeHumanSpawnSnap(nullptr, sizeof(pkt), 0x3u, decoded),
          "decodeHumanSpawnSnap rejects null buffer");
    check(!decodeHumanSpawnSnap((const BYTE*)&pkt, sizeof(pkt), 0x1u, decoded),
          "decodeHumanSpawnSnap rejects seat outside humanMask");

    HumanSpawnSnapPacket initBot = pkt; initBot.seat = 5; initBot.flags = 1;
    check(decodeHumanSpawnSnap((const BYTE*)&initBot, sizeof(initBot), 0x3u, decoded, 0xFFFCu) && decoded.seat == 5,
          "decodeHumanSpawnSnap accepts initial bot seat when botMask supplied");
    initBot.flags = 0;
    check(!decodeHumanSpawnSnap((const BYTE*)&initBot, sizeof(initBot), 0x3u, decoded, 0xFFFCu),
          "decodeHumanSpawnSnap rejects non-initial bot seat even when botMask supplied");

    HumanSpawnSnapPacket badMagic = pkt; badMagic.magic = 0x12345678u;
    check(!decodeHumanSpawnSnap((const BYTE*)&badMagic, sizeof(badMagic), 0x3u, decoded),
          "decodeHumanSpawnSnap rejects wrong magic");

    HumanSpawnSnapPacket badSeat = pkt; badSeat.seat = 16;
    check(!decodeHumanSpawnSnap((const BYTE*)&badSeat, sizeof(badSeat), 0xFFFFu, decoded),
          "decodeHumanSpawnSnap rejects out-of-range seat");

    HumanSpawnSnapPacket badCoord = pkt; badCoord.pos[1] = std::numeric_limits<float>::quiet_NaN();
    check(!decodeHumanSpawnSnap((const BYTE*)&badCoord, sizeof(badCoord), 0x3u, decoded),
          "decodeHumanSpawnSnap rejects NaN position");

    HumanSpawnSnapPacket absurdCoord = pkt; absurdCoord.pos[2] = 50000.0f;
    check(!decodeHumanSpawnSnap((const BYTE*)&absurdCoord, sizeof(absurdCoord), 0x3u, decoded),
          "decodeHumanSpawnSnap rejects absurd coordinate");

    HumanSpawnSnapPacket badYaw = pkt; badYaw.yawDeg = std::numeric_limits<float>::infinity();
    check(!decodeHumanSpawnSnap((const BYTE*)&badYaw, sizeof(badYaw), 0x3u, decoded),
          "decodeHumanSpawnSnap rejects Inf yaw");

    // Verify native CheckRespawn alignment decision across all modes & states.
    check(shouldForceVisibleRespawn(0, 2, true, false), "DM dead seat aligns native respawn");
    check(shouldForceVisibleRespawn(3, 3, true, false), "Training dying seat aligns native respawn");
    check(shouldForceVisibleRespawn(4, 2, true, false), "Coin dead seat aligns native respawn");
    check(shouldForceVisibleRespawn(6, 2, true, false), "PVE dead seat with lives aligns native respawn");
    check(!shouldForceVisibleRespawn(6, 2, false, false), "PVE dead seat with 0 lives does not force respawn");
    check(!shouldForceVisibleRespawn(5, 2, true, false), "TDM round mode does not force CheckRespawn");
    check(!shouldForceVisibleRespawn(4, 0, true, false), "Already alive seat does not force CheckRespawn");
    check(!shouldForceVisibleRespawn(4, 2, true, true), "Initial spawn never forces CheckRespawn");
}

static void testPvpGunplayFidelity() {
    using namespace reborn::bots;

    // 1. Torso center-mass aiming never locks onto chibi head height (>= 0.85m running / 1.17m standing).
    const float aimLow = computePvpAimHeightOffset(10.0f, -1.0f);
    const float aimMid = computePvpAimHeightOffset(10.0f, 0.0f);
    const float aimHigh = computePvpAimHeightOffset(10.0f, 1.0f);
    check(fabsf(aimMid - 0.62f) < 0.001f, "PVP default aim targets center-mass running torso y=0.62m");
    check(fabsf(aimLow - 0.54f) < 0.001f && fabsf(aimHigh - 0.70f) < 0.001f, "PVP aim band covers lower center mass below the running head");
    check(fabsf(computePvpAimHeightOffset(std::numeric_limits<float>::quiet_NaN(),
                                          std::numeric_limits<float>::infinity()) - 0.62f) < 0.001f,
          "PVP aim height handles NaN/Inf safely");

    // 2. LOS gating is enforced across every mode (including PVP modes 0, 4, 5 and PVE mode 6).
    for (int m : { 0, 4, 5, 6 }) {
        check(shouldBotFireTarget(m, 0, true), "bot fires when target locked with clear LOS");
        check(!shouldBotFireTarget(m, 0, false), "bot never fires through walls without LOS");
        check(!shouldBotFireTarget(m, -1, true), "bot never fires without target");
    }

    // 3. Retail movement/airborne spread & burst recoil simulation across all archetypes.
    for (auto kind : { WeaponArchetype::Rifle, WeaponArchetype::Smg, WeaponArchetype::Shotgun,
                       WeaponArchetype::Sniper, WeaponArchetype::Pistol }) {
        const PvpGunplayTuning t = pvpGunplayTuning(kind);
        check(t.fireIntervalSec >= 0.14f && t.burstPauseSec >= 0.50f, "PVP pacing has realistic burst pauses");
        check(t.engageRangeMaxM >= 20.0f && t.engageRangeMaxM <= 55.0f, "PVP engage range is realistic");

        PvpRecoilState rec = {};
        const float standSpread = computePvpEffectiveSpreadDeg(kind, 1.0f, 0.0f, false, rec);
        const float runSpread = computePvpEffectiveSpreadDeg(kind, 1.0f, 3.0f, false, rec);
        const float jumpSpread = computePvpEffectiveSpreadDeg(kind, 1.0f, 3.0f, true, rec);
        check(standSpread > 1.0f && runSpread > standSpread + 1.0f, "PVP running spread exceeds standing spread");
        check(jumpSpread > runSpread + 6.0f, "PVP airborne spread simulates retail jump bloom");

        if (kind == WeaponArchetype::Rifle || kind == WeaponArchetype::Smg) {
            applyPvpShotRecoil(rec, kind, 1.0f);
            for (int frame = 0; frame < 12; ++frame) decayPvpRecoil(rec, kind, t.fireIntervalSec / 12.0f);
            check(rec.pitchClimbDeg > 0.0f && rec.yawKickDeg > 0.0f && rec.bloomDeg > 0.0f,
                  "automatic recoil and bloom survive until the next round in a burst");
        }
        for (int shot = 0; shot < 12; ++shot) {
            applyPvpShotRecoil(rec, kind, 1.0f);
        }
        check(rec.pitchClimbDeg > 0.0f && rec.pitchClimbDeg <= t.recoilMaxPitchDeg + 0.001f,
              "PVP pitch recoil climbs and clamps to weapon max");
        check(rec.yawKickDeg <= t.recoilMaxYawDeg + 0.001f && rec.yawKickDeg >= -t.recoilMaxYawDeg - 0.001f,
              "PVP yaw recoil clamps to weapon max");
        check(rec.bloomDeg > 0.0f && rec.bloomDeg <= t.bloomMaxDeg + 0.001f,
              "PVP accuracy bloom climbs and clamps to max");
        const float burstSpread = computePvpEffectiveSpreadDeg(kind, 1.0f, 3.0f, false, rec);
        check(burstSpread > runSpread + 1.0f, "sustained PVP burst widens effective spread");

        // Recovery over 2 seconds returns recoil and bloom cleanly to zero.
        for (int step = 0; step < 60; ++step) decayPvpRecoil(rec, kind, 0.033f);
        check(rec.pitchClimbDeg == 0.0f && rec.yawKickDeg == 0.0f && rec.bloomDeg == 0.0f,
              "PVP recoil and bloom fully recover between bursts");
    }

    // 4. Sniper running penalty specifically prevents run-and-gun laser sniping.
    {
        PvpRecoilState empty = {};
        const float sniperStand = computePvpEffectiveSpreadDeg(WeaponArchetype::Sniper, 1.0f, 0.0f, false, empty);
        const float sniperRun = computePvpEffectiveSpreadDeg(WeaponArchetype::Sniper, 1.0f, 3.0f, false, empty);
        check(sniperRun >= sniperStand + 4.0f, "PVP sniper suffers heavy movement spread while strafing");
    }

    // 5. Non-finite recoil/spread inputs recover safely without NaN propagation.
    {
        PvpRecoilState bad = {
            std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity()
        };
        const float sp = computePvpEffectiveSpreadDeg(WeaponArchetype::Rifle,
            std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), false, bad);
        check(isfinite(sp) && sp > 0.0f && sp < 30.0f, "effective spread sanitizes non-finite inputs");
        decayPvpRecoil(bad, WeaponArchetype::Rifle, 0.1f);
        check(bad.pitchClimbDeg == 0.0f && bad.yawKickDeg == 0.0f && bad.bloomDeg == 0.0f,
              "decayPvpRecoil cleans corrupted non-finite state");
        applyPvpShotRecoil(bad, WeaponArchetype::Rifle, std::numeric_limits<float>::quiet_NaN());
        check(isfinite(bad.pitchClimbDeg) && isfinite(bad.yawKickDeg) && isfinite(bad.bloomDeg),
              "applyPvpShotRecoil ignores non-finite yaw sign");
    }
}

int main() {
    testPveHitFix();
    testRosterAndMath();
    testMovementRegression();
    testNonFiniteSafety();
    testHumanSpawnSnapAlignment();
    testPvpGunplayFidelity();
    printf("ALL PASS (%d checks)\n", gPassed);
    return 0;
}
