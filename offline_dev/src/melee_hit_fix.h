#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace reborn {

// Build provenance: retail patrix_md.dll (version 08061301, x86,
// SHA-256 a34aab2445cf2be4db0368f377f2a6fb3b8d484578bb65691114d021bc55c05d).
//
// Root causes of missed melee hits in retail patrix_md.dll:
// 1. Knife / BulletType==4 (CBulletNode::MeleeBulletUpdate, RVA 0x646A0):
//    - At RVA 0x647F5, retail loads [bullet + 0x22C] (FireGunRange = 0.0f in
//      knife_bullet.node) instead of [bullet + 0x228] (MeleeRange = 2.0f),
//      collapsing the melee ray length to 0.0 meters.
//    - Even after restoring MeleeRange, retail only performs a zero-width
//      triangle raycast (0x7FA30) from the offset weapon hand bone with no
//      sweep arc or body-radius tolerance, frequently missing thin/strafing
//      or point-blank targets in third-person combat.
// 2. Lightsaber & Caidao / BulletType==10 (RVA 0x66CC0):
//    - Retail tests 3D distance |targetFeetPos - bulletMuzzlePos| <= scale * 1.5m
//      (0x67459..0x674C5). Because muzzle height is ~1.2m above target feet,
//      vertical separation consumes ~1.2m of the 1.5m 3D budget, collapsing
//      horizontal reach to ~0.9m (barely chest contact) and 0m on slopes.
//    - Retail passes dot / (|v1|*|v2|) into acosf() without clamping to [-1, 1]
//      (0x675D8..0x6760A); when aiming directly at a target, float rounding
//      above 1.0 produces NaN, which triggers `test ah, 5; jp skip`.
//    - Retail uses the right-hand weapon spawn position exclusively, so
//      point-blank opponents beside/inside the attacker's swing can fall
//      behind the muzzle origin and fail the angle test.
//
// This module fixes the 0x647F5 MeleeRange load and hooks the two CBulletNode::Update
// dispatch call sites (0x6FEA0 for Melee, 0x6FEEC for Lightsaber) with zero byte
// overlap against PveHitSelfFilterFix (0x64965, 0x66F53).
namespace melee {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct TargetSample {
    Vec3 feetPos = {};
    Vec3 bboxCenter = {};
    Vec3 bboxExtents = {};
};

struct MeleeEvalResult {
    bool hit = false;
    float horizDist = 0.0f;
    float dist3D = 0.0f;
    float angleDeg = 180.0f;
    Vec3 aimPoint = {};
};

inline float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

inline bool finiteVec3(const Vec3& v) {
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}

inline bool normalizeVec3(const Vec3& v, Vec3& out) {
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (!isfinite(lenSq) || lenSq <= 1e-10f) return false;
    const float inv = 1.0f / sqrtf(lenSq);
    out = { v.x * inv, v.y * inv, v.z * inv };
    return true;
}

inline float clampedAngleDeg(const Vec3& aUnit, const Vec3& bUnit) {
    const float dot = clampf(aUnit.x * bUnit.x + aUnit.y * bUnit.y + aUnit.z * bUnit.z, -1.0f, 1.0f);
    return acosf(dot) * (180.0f / 3.14159265358979323846f);
}

// Pure melee hit-volume check shared by Knife sweep fallback and Lightsaber cleave.
// Measures reach horizontally to the target's bounding cylinder surface and clamps
// aim height onto the target's torso segment so vertical stance/slope differences
// neither shrink reach nor force the cone ray into the floor.
inline MeleeEvalResult evaluateMeleeCone(
    const Vec3& origin,
    const Vec3& rawDir,
    const TargetSample& target,
    float baseRange,
    float maxAngleDeg,
    float surfaceMargin)
{
    MeleeEvalResult res;
    if (!finiteVec3(origin) || !finiteVec3(rawDir) || !finiteVec3(target.feetPos) ||
        !isfinite(baseRange) || baseRange <= 0.0f || !isfinite(maxAngleDeg) || maxAngleDeg <= 0.0f) {
        return res;
    }

    Vec3 dirUnit;
    if (!normalizeVec3(rawDir, dirUnit)) return res;

    const float cx = isfinite(target.bboxCenter.x) ? target.bboxCenter.x : 0.0f;
    const float cy = isfinite(target.bboxCenter.y) ? target.bboxCenter.y : 0.85f;
    const float cz = isfinite(target.bboxCenter.z) ? target.bboxCenter.z : 0.0f;
    const float hx = isfinite(target.bboxExtents.x) ? fabsf(target.bboxExtents.x) : 0.35f;
    const float hy = isfinite(target.bboxExtents.y) ? fabsf(target.bboxExtents.y) : 0.85f;
    const float hz = isfinite(target.bboxExtents.z) ? fabsf(target.bboxExtents.z) : 0.35f;

    const float targetRadius = clampf(hypotf(hx, hz), 0.35f, 0.75f);
    float minY = target.feetPos.y + (cy - hy);
    if (minY < target.feetPos.y) minY = target.feetPos.y;
    float maxY = target.feetPos.y + (cy + hy);
    if (maxY < target.feetPos.y + 1.40f) maxY = target.feetPos.y + 1.40f;

    // Reject targets on another floor well above or below the attacker's swing plane.
    if (origin.y < minY - 0.65f || origin.y > maxY + 0.65f) return res;

    const float aimLow = minY + 0.25f;
    const float aimHigh = (maxY - 0.15f > aimLow) ? (maxY - 0.15f) : aimLow;
    const float aimY = clampf(origin.y, aimLow, aimHigh);
    const Vec3 aimPt = { target.feetPos.x + cx, aimY, target.feetPos.z + cz };

    const float dx = aimPt.x - origin.x;
    const float dy = aimPt.y - origin.y;
    const float dz = aimPt.z - origin.z;
    const float horizDist = hypotf(dx, dz);
    const float dist3D = sqrtf(dx * dx + dy * dy + dz * dz);

    res.horizDist = horizDist;
    res.dist3D = dist3D;
    res.aimPoint = aimPt;

    const float maxReach = baseRange + targetRadius + surfaceMargin;
    if (horizDist > maxReach) return res;

    // Point-blank body overlap: an enemy pressed against the attacker should not
    // slip outside the slash arc due to weapon-bone parallax.
    if (horizDist <= targetRadius + 0.40f) {
        res.angleDeg = 0.0f;
        res.hit = true;
        return res;
    }

    Vec3 toTarget;
    if (!normalizeVec3({ dx, dy, dz }, toTarget)) {
        res.angleDeg = 0.0f;
        res.hit = true;
        return res;
    }

    // Third-person camera aim often pitches downward toward the floor/feet when fighting
    // at 1-2m range. Because floor-level separation is already gated above, evaluate the
    // melee slash arc in the horizontal XZ plane whenever the player is not looking
    // nearly straight up or down (|dir.y| <= 0.90, i.e., within ~64 deg of horizontal).
    const float dirHorizLen = hypotf(dirUnit.x, dirUnit.z);
    if (fabsf(dirUnit.y) <= 0.90f && dirHorizLen > 1e-4f && horizDist > 1e-4f) {
        const Vec3 dirXZ = { dirUnit.x / dirHorizLen, 0.0f, dirUnit.z / dirHorizLen };
        const Vec3 targetXZ = { dx / horizDist, 0.0f, dz / horizDist };
        res.angleDeg = clampedAngleDeg(dirXZ, targetXZ);
    } else {
        res.angleDeg = clampedAngleDeg(dirUnit, toTarget);
    }
    res.hit = (res.angleDeg <= maxAngleDeg);
    return res;
}

// Evaluates melee cone from both attacker torso and weapon muzzle (when close) so
// third-person right-hand weapon parallax neither drops centered crosshair swings nor
// drops point-blank enemies standing beside the muzzle bone.
inline MeleeEvalResult evaluateMeleeConeDualOrigin(
    const Vec3& torsoOrigin,
    const Vec3& muzzleOrigin,
    const Vec3& rawDir,
    const TargetSample& target,
    float baseRange,
    float maxAngleDeg,
    float surfaceMargin)
{
    MeleeEvalResult best = evaluateMeleeCone(torsoOrigin, rawDir, target, baseRange, maxAngleDeg, surfaceMargin);
    if (finiteVec3(torsoOrigin) && finiteVec3(muzzleOrigin)) {
        const float sep = hypotf(muzzleOrigin.x - torsoOrigin.x, muzzleOrigin.z - torsoOrigin.z);
        if (sep > 0.05f && sep <= 1.25f) {
            const MeleeEvalResult muzzleEval =
                evaluateMeleeCone(muzzleOrigin, rawDir, target, baseRange, maxAngleDeg, surfaceMargin);
            if (muzzleEval.hit && (!best.hit || muzzleEval.angleDeg < best.angleDeg)) {
                return muzzleEval;
            }
        }
    }
    return best;
}

} // namespace melee

class MeleeHitFix {
    using BulletUpdateFn = void (__thiscall*)(BYTE*, float);

    static constexpr DWORD kMeleeRangeLoadRva = 0x647F5;
    static constexpr DWORD kMeleeCallSiteRva = 0x6FEA0;
    static constexpr DWORD kLightsaberCallSiteRva = 0x6FEEC;
    static constexpr BYTE kExpectedRangeLoad[6] = { 0xD9, 0x83, 0x2C, 0x02, 0x00, 0x00 };
    static constexpr BYTE kPatchedRangeLoad[6]  = { 0xD9, 0x83, 0x28, 0x02, 0x00, 0x00 };
    static constexpr BYTE kExpectedMeleeCall[5] = { 0xE8, 0xFB, 0x47, 0xFF, 0xFF };
    static constexpr BYTE kExpectedSaberCall[5] = { 0xE8, 0xCF, 0x6D, 0xFF, 0xFF };

    inline static MeleeHitFix* active = nullptr;
    BYTE* core = nullptr;
    FILE* output = nullptr;
    bool installed = false;
    BulletUpdateFn retailMeleeUpdate = nullptr;
    BulletUpdateFn retailSaberUpdate = nullptr;
    unsigned knifeSwings = 0;
    unsigned knifeSweepHits = 0;
    unsigned saberSwings = 0;
    unsigned saberHits = 0;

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

    static bool getSceneParamBool(void* smgr, const char* key) {
        if (!smgr || !key) return false;
        auto getParams = (void* (__thiscall*)(void*))(*(void***)smgr)[0x120 / 4];
        void* params = getParams ? getParams(smgr) : nullptr;
        if (!params) return false;
        auto getBool = (bool (__thiscall*)(void*, const char*))(*(void***)params)[0x144 / 4];
        return getBool ? getBool(params, key) : false;
    }

    static BYTE* getRootNode(void* smgr) {
        if (!smgr) return nullptr;
        auto getRoot = (BYTE* (__thiscall*)(void*))(*(void***)smgr)[0x9C / 4];
        return getRoot ? getRoot(smgr) : nullptr;
    }

    static DWORD getNodeType(BYTE* node) {
        if (!node) return 0;
        auto fn = (DWORD (__thiscall*)(void*))(*(void***)node)[0x8C / 4];
        return fn ? fn(node) : 0;
    }

    static melee::Vec3 getNodePos(BYTE* node) {
        melee::Vec3 out = {};
        if (!node) return out;
        auto fn = (float* (__thiscall*)(void*, float*))(*(void***)node)[0x6C / 4];
        if (!fn) return out;
        float buf[3] = {};
        float* ptr = fn(node, buf);
        if (ptr) out = { ptr[0], ptr[1], ptr[2] };
        return out;
    }

    static melee::Vec3 getNodeAbsPos(BYTE* node) {
        melee::Vec3 out = {};
        if (!node) return out;
        auto fn = (float* (__thiscall*)(void*, float*))(*(void***)node)[0x74 / 4];
        if (!fn) return out;
        float buf[3] = {};
        float* ptr = fn(node, buf);
        if (ptr) out = { ptr[0], ptr[1], ptr[2] };
        return out;
    }

    static void readPlayerBBox(BYTE* node, melee::Vec3& center, melee::Vec3& extents) {
        center = { 0.0f, 0.85f, 0.0f };
        extents = { 0.35f, 0.85f, 0.35f };
        if (!node) return;
        auto fn = (const float* (__thiscall*)(void*))(*(void***)node)[0x20 / 4];
        const float* box = fn ? fn(node) : nullptr;
        if (box) {
            center = { box[0], box[1], box[2] };
            extents = { box[3], box[4], box[5] };
        }
    }

    static bool isSelfActor(BYTE* targetNode, BYTE* bullet) {
        return *(DWORD*)(targetNode + 0x189C) == *(DWORD*)(bullet + 0xB8) &&
               *(DWORD*)(targetNode + 0x18A0) == *(DWORD*)(bullet + 0xBC);
    }

    static bool isTargetAlive(BYTE* targetNode) {
        const DWORD kind = *(DWORD*)(targetNode + 0x18E8);
        if (kind == 0) {
            BYTE* player = *(BYTE**)(targetNode + 0x18E0);
            BYTE* unit = player ? *(BYTE**)(player + 0xAC) : nullptr;
            return unit != nullptr && *(int*)(unit + 0x80) == 0;
        }
        if (kind == 1) {
            BYTE* monster = *(BYTE**)(targetNode + 0x18E4);
            BYTE* unit = monster ? *(BYTE**)(monster + 0x14) : nullptr;
            LONG* encHp = unit ? *(LONG**)(unit + 0x88) : nullptr;
            return encHp != nullptr && (~(*encHp)) > 0;
        }
        return false;
    }

    static void collectSceneNodes(
        BYTE* root,
        BYTE* bullet,
        std::vector<BYTE*>& targets,
        std::vector<BYTE*>& walls,
        BYTE*& attackerNode)
    {
        targets.clear();
        walls.clear();
        attackerNode = nullptr;
        if (!root) return;

        std::vector<BYTE*> queue;
        queue.reserve(128);
        queue.push_back(root);
        for (size_t q = 0; q < queue.size() && q < 4096; ++q) {
            BYTE* node = queue[q];
            if (!node) continue;
            const DWORD type = getNodeType(node);
            if (type == 0x10002u) {
                if (isSelfActor(node, bullet)) {
                    attackerNode = node;
                } else {
                    targets.push_back(node);
                }
            } else if (type == 0x10006u) {
                walls.push_back(node);
            }
            // Irrlicht ISceneNode::Children intrusive doubly-linked list at node+0x80.
            BYTE* listHead = node + 0x80;
            BYTE* cur = *(BYTE**)listHead;
            size_t safety = 0;
            while (cur && cur != listHead && safety < 2048) {
                BYTE* child = *(BYTE**)(cur + 8);
                if (child) queue.push_back(child);
                cur = *(BYTE**)cur;
                ++safety;
            }
        }
    }

    static bool isBlockedByWall(const std::vector<BYTE*>& walls, const melee::Vec3& origin, const melee::Vec3& targetPt) {
        const float dx = targetPt.x - origin.x;
        const float dy = targetPt.y - origin.y;
        const float dz = targetPt.z - origin.z;
        const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!isfinite(dist) || dist <= 0.15f) return false;
        const float inv = 1.0f / dist;
        const float ray[6] = { origin.x, origin.y, origin.z, dx * inv, dy * inv, dz * inv };
        const float checkDist = dist - 0.10f;

        using GetSelFn = void* (__thiscall*)(void*);
        using SelHitFn = bool (__thiscall*)(void*, float*, float*, const float*, float*, void*, void*);
        for (BYTE* wall : walls) {
            if (!wall) continue;
            auto getSel = (GetSelFn)(*(void***)wall)[0x80 / 4];
            void* sel = getSel ? getSel(wall) : nullptr;
            if (!sel) continue;
            auto selHit = (SelHitFn)(*(void***)sel)[0x10 / 4];
            if (!selHit) continue;
            float tri[9] = {};
            float normal[3] = {};
            float hitDist = checkDist;
            if (selHit(sel, tri, normal, ray, &hitDist, nullptr, nullptr) && hitDist < checkDist) {
                return true;
            }
        }
        return false;
    }

    static bool checkRetailKnifeRayHitsEnemy(
        BYTE* core,
        BYTE* bullet,
        const melee::Vec3& origin,
        const melee::Vec3& dir,
        float range,
        const std::vector<BYTE*>& targets,
        const std::vector<BYTE*>& walls)
    {
        if (range <= 0.0f) return false;
        float closestDist = range;
        bool hitEnemy = false;
        const float ray[6] = { origin.x, origin.y, origin.z, dir.x, dir.y, dir.z };

        // Check walls first to cap max distance.
        using GetSelFn = void* (__thiscall*)(void*);
        using SelHitFn = bool (__thiscall*)(void*, float*, float*, const float*, float*, void*, void*);
        for (BYTE* wall : walls) {
            if (!wall) continue;
            auto getSel = (GetSelFn)(*(void***)wall)[0x80 / 4];
            void* sel = getSel ? getSel(wall) : nullptr;
            if (!sel) continue;
            auto selHit = (SelHitFn)(*(void***)sel)[0x10 / 4];
            if (!selHit) continue;
            float tri[9] = {};
            float normal[3] = {};
            float d = closestDist;
            if (selHit(sel, tri, normal, ray, &d, nullptr, nullptr) && d < closestDist) {
                closestDist = d;
            }
        }

        // Exact retail CPlayerNode mesh raycast (0x7FA30).
        using PlayerRayFn = bool (__thiscall*)(BYTE*, const float*, float*, float*, float*, float*, void*, DWORD*);
        auto playerRay = (PlayerRayFn)(core + 0x7FA30);
        void* holeImg = *(void**)(bullet + 0x298);
        for (BYTE* target : targets) {
            if (!target || !isTargetAlive(target)) continue;
            float d = closestDist;
            float tri[9] = {};
            float uv[3] = {};
            float part[4] = {};
            DWORD color = 0xFF000000u;
            if (playerRay(target, ray, &d, part, uv, tri, holeImg, &color) && d <= closestDist) {
                closestDist = d;
                hitEnemy = true;
            }
        }
        return hitEnemy;
    }

    static void applyNativeMeleeHit(
        BYTE* core,
        BYTE* bullet,
        BYTE* targetNode,
        const melee::Vec3& origin,
        const melee::Vec3& hitPt,
        bool logicOnly,
        int bulletType,
        int knockbackArg,
        int elemDamage,
        int isKnifeArg)
    {
        auto getSystem = (BYTE* (__cdecl*)())(core + 0xA2BA0);
        BYTE* system = getSystem ? getSystem() : nullptr;
        BYTE* gm = system ? *(BYTE**)(system + 0xE80) : nullptr;
        if (!gm) return;

        const DWORD kind = *(DWORD*)(targetNode + 0x18E8);
        BYTE* player = (kind == 0) ? *(BYTE**)(targetNode + 0x18E0) : nullptr;
        BYTE* monster = (kind == 1) ? *(BYTE**)(targetNode + 0x18E4) : nullptr;
        if (!player && !monster) return;

        const float originArr[3] = { origin.x, origin.y, origin.z };
        const float hitArr[3] = { hitPt.x, hitPt.y, hitPt.z };

        if (kind == 0 && player) {
            BYTE* unit = *(BYTE**)(player + 0xAC);
            if (unit) {
                auto setHitDir = (void (__thiscall*)(void*, const float*, const float*))(core + 0x304D0);
                setHitDir(unit, hitArr, originArr);
            }
        }

        const int mode = *(int*)(gm + 0x168);
        const bool isOnline = (*(BYTE*)(gm + 0x257) != 0);
        const int damage = (int)(*(float*)(bullet + 0x1A4));
        const DWORD attackerTag = *(DWORD*)(bullet + 0xBC);
        const DWORD targetTag = *(DWORD*)(targetNode + 0x18A0);

        using ApplyPlayerDmgFn = void (__thiscall*)(
            void*, int, int, const float*, const float*, int,
            DWORD, DWORD, int, int, int, int, int, int);

        // Exact retail damage gating (0x64EA1..0x650C7 and 0x67671..0x6790D):
        const bool canApplyPlayerDmg =
            (mode != 6) && (logicOnly || !isOnline || mode == 3);
        if (canApplyPlayerDmg && kind == 0 && player) {
            BYTE* unit = *(BYTE**)(player + 0xAC);
            if (unit) {
                auto applyDmg = (ApplyPlayerDmgFn)(core + 0x32D20);
                applyDmg(unit, 0, damage, hitArr, originArr, 0,
                    attackerTag, targetTag, 100, knockbackArg, 0, bulletType, elemDamage, isKnifeArg);
            }
        } else if (!logicOnly && mode == 6 && kind == 0 && player && attackerTag == 0x32u) {
            BYTE* bulletGm = *(BYTE**)(bullet + 0x208);
            if (bulletGm && *(DWORD*)(player + 0x40) == *(DWORD*)(bulletGm + 0x260)) {
                BYTE* unit = *(BYTE**)(player + 0xAC);
                if (unit) {
                    auto notifyHit = (void (__thiscall*)(void*))(core + 0x2F080);
                    notifyHit(unit);
                    auto applyNpcDmg = (ApplyPlayerDmgFn)(core + 0x2E8F0);
                    applyNpcDmg(unit, 0, damage, hitArr, originArr, 0,
                        attackerTag, targetTag, 100, knockbackArg, 0, bulletType, elemDamage, isKnifeArg);
                }
            }
        }

        // PVE monster target damage path (mirrors 0x65010..0x650C2 and 0x6782B..0x67908).
        BYTE* bulletGm = *(BYTE**)(bullet + 0x208);
        if (kind == 1 && monster && bulletGm && attackerTag == *(DWORD*)(bulletGm + 0x260)) {
            if (!logicOnly || !isOnline || mode == 3) {
                BYTE* monsterUnit = *(BYTE**)(monster + 0x14);
                if (monsterUnit) {
                    auto preHit = (void (__thiscall*)(void*))(core + 0x3DC40);
                    preHit(monsterUnit);
                    auto applyMonsterDmg = (ApplyPlayerDmgFn)(core + 0x3E870);
                    applyMonsterDmg(monsterUnit, 0, damage, hitArr, originArr, 0,
                        attackerTag, targetTag, 100, knockbackArg, 0, bulletType, elemDamage, isKnifeArg);
                }
            }
        }
    }

    static void deleteBulletNode(void* smgr, BYTE* bullet) {
        if (!smgr || !bullet) return;
        auto delFn = (void (__thiscall*)(void*, void*))(*(void***)smgr)[0x114 / 4];
        if (delFn) delFn(smgr, bullet);
    }

    static void __fastcall onMeleeBulletUpdate(BYTE* bullet, void*, float dt) {
        MeleeHitFix* fix = active;
        if (!fix || !bullet) return;
        const int bulletType = *(int*)(bullet + 0xE0);
        const float meleeRange = *(float*)(bullet + 0x228);
        const float damage = *(float*)(bullet + 0x1A4);
        void* smgr = *(void**)(bullet + 0xA4);
        if (bulletType != 4 || !isfinite(meleeRange) || meleeRange <= 0.0f ||
            !isfinite(damage) || damage <= 0.0f || !smgr || getSceneParamBool(smgr, "IRR_Editor")) {
            fix->retailMeleeUpdate(bullet, dt);
            return;
        }

        ++fix->knifeSwings;
        const bool logicOnly = getSceneParamBool(smgr, "IRR_LogicOnly");
        const melee::Vec3 bulletPos = getNodePos(bullet);
        const melee::Vec3 bulletDir = {
            *(float*)(bullet + 0x1E4),
            *(float*)(bullet + 0x1E8),
            *(float*)(bullet + 0x1EC),
        };

        std::vector<BYTE*> targets;
        std::vector<BYTE*> walls;
        BYTE* attackerNode = nullptr;
        collectSceneNodes(getRootNode(smgr), bullet, targets, walls, attackerNode);

        // If retail's exact triangle raycast already hits a living enemy (with MeleeRange=2.0
        // restored at 0x647F5), defer completely to retail for native headshots/decals/effects.
        if (checkRetailKnifeRayHitsEnemy(fix->core, bullet, bulletPos, bulletDir, meleeRange, targets, walls)) {
            fix->retailMeleeUpdate(bullet, dt);
            return;
        }

        // Sweep fallback: prevent third-person hand-bone offset and narrow paper silhouettes
        // from dropping close frontal knife slashes.
        melee::Vec3 origin = bulletPos;
        if (attackerNode) {
            const melee::Vec3 aFeet = getNodeAbsPos(attackerNode);
            melee::Vec3 aCenter, aExt;
            readPlayerBBox(attackerNode, aCenter, aExt);
            const melee::Vec3 aTorso = { aFeet.x + aCenter.x, aFeet.y + aCenter.y, aFeet.z + aCenter.z };
            if (melee::finiteVec3(aTorso)) origin = aTorso;
        }

        BYTE* bestTarget = nullptr;
        melee::MeleeEvalResult bestEval = {};
        bestEval.horizDist = 1e9f;

        for (BYTE* target : targets) {
            if (!target || !isTargetAlive(target)) continue;
            melee::TargetSample sample;
            sample.feetPos = getNodeAbsPos(target);
            readPlayerBBox(target, sample.bboxCenter, sample.bboxExtents);
            const auto eval = melee::evaluateMeleeConeDualOrigin(
                origin, bulletPos, bulletDir, sample, meleeRange, 45.0f, 0.20f);
            if (!eval.hit) continue;
            if (isBlockedByWall(walls, origin, eval.aimPoint)) continue;
            if (eval.horizDist < bestEval.horizDist) {
                bestTarget = target;
                bestEval = eval;
            }
        }

        if (!bestTarget) {
            // No enemy in sweep cone either: let retail run wall mark / sound / deletion.
            fix->retailMeleeUpdate(bullet, dt);
            return;
        }

        ++fix->knifeSweepHits;
        applyNativeMeleeHit(fix->core, bullet, bestTarget, origin, bestEval.aimPoint,
            logicOnly, 4, 0, 0, 1);

        // Play knife body-hit sound (0x613A0) in visible scene matching retail 0x650D2.
        if (!logicOnly) {
            const float hitArr[3] = { bestEval.aimPoint.x, bestEval.aimPoint.y, bestEval.aimPoint.z };
            auto playSound = (void (__thiscall*)(void*, int, int, const float*))(fix->core + 0x613A0);
            playSound(bullet, 1, 0, hitArr);
        }
        deleteBulletNode(smgr, bullet);
    }

    static void __fastcall onLightsaberUpdate(BYTE* bullet, void*, float dt) {
        MeleeHitFix* fix = active;
        if (!fix || !bullet) return;
        void* smgr = *(void**)(bullet + 0xA4);
        if (!smgr || getSceneParamBool(smgr, "IRR_Editor")) return;
        const int bulletType = *(int*)(bullet + 0xE0);
        if (bulletType != 10) {
            fix->retailSaberUpdate(bullet, dt);
            return;
        }

        ++fix->saberSwings;
        const bool logicOnly = getSceneParamBool(smgr, "IRR_LogicOnly");
        const melee::Vec3 bulletPos = getNodePos(bullet);
        const melee::Vec3 bulletAbs = getNodeAbsPos(bullet);
        const melee::Vec3 bulletDir = {
            *(float*)(bullet + 0x1E4),
            *(float*)(bullet + 0x1E8),
            *(float*)(bullet + 0x1EC),
        };

        // Preserve retail swing effect spawn (0x6705E).
        const float absArr[3] = { bulletAbs.x, bulletAbs.y, bulletAbs.z };
        auto spawnSwingFx = (void (__thiscall*)(void*, const float*))(fix->core + 0x615E0);
        spawnSwingFx(bullet, absArr);

        float rangeScale = *(float*)(bullet + 0x2A8);
        if (!isfinite(rangeScale) || rangeScale <= 0.0f) rangeScale = 1.0f;
        const float fireGunRange = *(float*)(bullet + 0x22C);
        float fireGunAngle = *(float*)(bullet + 0x230);
        if (!isfinite(fireGunAngle) || fireGunAngle <= 0.0f) fireGunAngle = 80.0f;
        const int elemDamage = *(int*)(bullet + 0x234);

        if (!isfinite(fireGunRange) || fireGunRange <= 0.0f) {
            deleteBulletNode(smgr, bullet);
            return;
        }

        std::vector<BYTE*> targets;
        std::vector<BYTE*> walls;
        BYTE* attackerNode = nullptr;
        collectSceneNodes(getRootNode(smgr), bullet, targets, walls, attackerNode);

        melee::Vec3 origin = bulletPos;
        if (attackerNode) {
            const melee::Vec3 aFeet = getNodeAbsPos(attackerNode);
            melee::Vec3 aCenter, aExt;
            readPlayerBBox(attackerNode, aCenter, aExt);
            const melee::Vec3 aTorso = { aFeet.x + aCenter.x, aFeet.y + aCenter.y, aFeet.z + aCenter.z };
            if (melee::finiteVec3(aTorso)) origin = aTorso;
        }

        const float scaledRange = rangeScale * fireGunRange;
        for (BYTE* target : targets) {
            if (!target || !isTargetAlive(target)) continue;
            melee::TargetSample sample;
            sample.feetPos = getNodeAbsPos(target);
            readPlayerBBox(target, sample.bboxCenter, sample.bboxExtents);
            // Measure horizontal reach to target surface (adding body radius + 0.30m blade margin),
            // evaluate horizontal slash arc, and clamp acos dot product to [-1, 1].
            const auto eval = melee::evaluateMeleeConeDualOrigin(
                origin, bulletPos, bulletDir, sample, scaledRange, fireGunAngle, 0.30f);
            if (!eval.hit) continue;
            if (isBlockedByWall(walls, origin, eval.aimPoint)) continue;

            ++fix->saberHits;
            applyNativeMeleeHit(fix->core, bullet, target, origin, eval.aimPoint,
                logicOnly, bulletType, 0x32, elemDamage, 0);
        }

        deleteBulletNode(smgr, bullet);
    }

public:
    bool isInstalled() const { return installed; }

    bool install(BYTE* moduleBase, FILE* log = nullptr) {
        if (installed) return true;
        if (!moduleBase || active) return false;

        if (!isCommittedReadable(moduleBase + kMeleeRangeLoadRva, sizeof(kExpectedRangeLoad)) ||
            memcmp(moduleBase + kMeleeRangeLoadRva, kExpectedRangeLoad, sizeof(kExpectedRangeLoad)) != 0) {
            if (log) { fprintf(log, "Melee hit fix verification failed at RVA 0x%lX\n", (unsigned long)kMeleeRangeLoadRva); fflush(log); }
            return false;
        }
        if (!isCommittedReadable(moduleBase + kMeleeCallSiteRva, sizeof(kExpectedMeleeCall)) ||
            memcmp(moduleBase + kMeleeCallSiteRva, kExpectedMeleeCall, sizeof(kExpectedMeleeCall)) != 0) {
            if (log) { fprintf(log, "Melee hit fix verification failed at RVA 0x%lX\n", (unsigned long)kMeleeCallSiteRva); fflush(log); }
            return false;
        }
        if (!isCommittedReadable(moduleBase + kLightsaberCallSiteRva, sizeof(kExpectedSaberCall)) ||
            memcmp(moduleBase + kLightsaberCallSiteRva, kExpectedSaberCall, sizeof(kExpectedSaberCall)) != 0) {
            if (log) { fprintf(log, "Melee hit fix verification failed at RVA 0x%lX\n", (unsigned long)kLightsaberCallSiteRva); fflush(log); }
            return false;
        }

        core = moduleBase;
        output = log;
        retailMeleeUpdate = (BulletUpdateFn)(core + 0x646A0);
        retailSaberUpdate = (BulletUpdateFn)(core + 0x66CC0);
        active = this;

        if (!writeBytes(core + kMeleeRangeLoadRva, kPatchedRangeLoad, sizeof(kPatchedRangeLoad))) {
            active = nullptr; core = nullptr; output = nullptr; return false;
        }

        BYTE meleeCall[5] = { 0xE8 };
        *(int*)(meleeCall + 1) = (int)((BYTE*)onMeleeBulletUpdate - (core + kMeleeCallSiteRva + 5));
        if (!writeBytes(core + kMeleeCallSiteRva, meleeCall, 5)) {
            writeBytes(core + kMeleeRangeLoadRva, kExpectedRangeLoad, sizeof(kExpectedRangeLoad));
            active = nullptr; core = nullptr; output = nullptr; return false;
        }

        BYTE saberCall[5] = { 0xE8 };
        *(int*)(saberCall + 1) = (int)((BYTE*)onLightsaberUpdate - (core + kLightsaberCallSiteRva + 5));
        if (!writeBytes(core + kLightsaberCallSiteRva, saberCall, 5)) {
            writeBytes(core + kMeleeCallSiteRva, kExpectedMeleeCall, sizeof(kExpectedMeleeCall));
            writeBytes(core + kMeleeRangeLoadRva, kExpectedRangeLoad, sizeof(kExpectedRangeLoad));
            active = nullptr; core = nullptr; output = nullptr; return false;
        }

        installed = true;
        if (output) {
            fprintf(output, "Melee hit fix installed knifeRange=0x228 knifeSweep=1 saberConeTorso=1 clampedAcos=1\n");
            fflush(output);
        }
        return true;
    }

    void restore() {
        if (!installed) return;
        writeBytes(core + kLightsaberCallSiteRva, kExpectedSaberCall, sizeof(kExpectedSaberCall));
        writeBytes(core + kMeleeCallSiteRva, kExpectedMeleeCall, sizeof(kExpectedMeleeCall));
        writeBytes(core + kMeleeRangeLoadRva, kExpectedRangeLoad, sizeof(kExpectedRangeLoad));
        if (output) {
            fprintf(output, "Melee hit fix released knifeSwings=%u knifeSweepHits=%u saberSwings=%u saberHits=%u\n",
                knifeSwings, knifeSweepHits, saberSwings, saberHits);
            fflush(output);
        }
        active = nullptr;
        core = nullptr;
        output = nullptr;
        retailMeleeUpdate = nullptr;
        retailSaberUpdate = nullptr;
        installed = false;
    }

    ~MeleeHitFix() { restore(); }
};

} // namespace reborn
