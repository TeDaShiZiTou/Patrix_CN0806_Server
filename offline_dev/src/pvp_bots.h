#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>

namespace reborn {
namespace bots {

constexpr int kMaxMatchPlayers = 16;
constexpr DWORD kBotRoleIdBase = 0x70000100u;

enum class WeaponArchetype : int {
    Rifle = 0,
    Smg = 1,
    Shotgun = 2,
    Sniper = 3,
    Pistol = 4,
};

struct ArchetypeTuning {
    float idealMinDist;
    float idealMaxDist;
    float fireIntervalSec;
    int burstMin;
    int burstMax;
    float burstPauseSec;
    float spreadDeg;
    float moveSpeed;
};

// Retail human movement speed verified from patrix_md.dll 0x1002AC5F + 0x10034C2B:
//   max CUnit->m_Velocity = 0.075 * MoveRate, integrated as (v_old + v_new) * dt * 25.0 = v * 50.0 * dt
//   => retail human speed = 3.75 * MoveRate m/s (~3.0..3.55 m/s armed, 3.75 m/s melee).
constexpr float kUnitVelocityScale = 50.0f;

inline ArchetypeTuning archetypeTuning(WeaponArchetype kind) {
    switch (kind) {
    case WeaponArchetype::Smg:     return { 5.0f, 17.0f, 0.14f, 5, 8, 0.35f, 3.1f, 3.50f };
    case WeaponArchetype::Shotgun: return { 3.0f, 10.5f, 0.78f, 2, 3, 0.55f, 3.6f, 3.45f };
    case WeaponArchetype::Sniper:  return { 16.0f, 48.0f, 1.15f, 1, 2, 0.65f, 1.4f, 3.05f };
    case WeaponArchetype::Pistol:  return { 5.0f, 20.0f, 0.28f, 3, 5, 0.45f, 2.7f, 3.45f };
    case WeaponArchetype::Rifle:
    default:                       return { 9.0f, 26.0f, 0.17f, 3, 5, 0.40f, 2.3f, 3.30f };
    }
}

// Retail patrix_md.dll (08061301) CWeapon::Fire (0x10097B1F) skips recoil and
// spread for pellet 0 when IRR_LogicOnly == true (Authority), because human
// clients apply movement bloom and recoil locally in LocalFire (0x10025FD0).
// Verified from GameData.pak rifle1.node:
//   Stand=0.60, Walk=1.00, Run=2.00, Jump=10.00, WAccuracyMax=2.00,
//   WRecoilFireX/Y=0.50/0.75, WRecoilMaxX/Y=8.00/12.00, WRecoilRecover=20.0.
// Verified by live 2D ray-grid scans of retail uncle/m1_adr.mp:
//   Standing head y=1.17..1.41m, running head y=0.85..1.09m;
//   Standing torso y=0.77..1.05m, running torso y=0.61..0.77m.
// PVP bots (mode != 6) simulate retail recoil climb, movement/airborne spread,
// center-mass torso aiming, and line-of-sight gating; PVE teammates (mode == 6)
// keep their existing cooperative behavior unchanged.
struct PvpGunplayTuning {
    float fireIntervalSec;
    int burstMin;
    int burstMax;
    float burstPauseSec;
    float standSpreadDeg;
    float moveSpreadAddDeg;
    float airborneSpreadAddDeg;
    float recoilPitchKickDeg;   // positive magnitude applied as upward (-pitch) kick
    float recoilYawKickDeg;
    float recoilMaxPitchDeg;
    float recoilMaxYawDeg;
    float recoilRecoverDegPerSec;
    float bloomPerShotDeg;
    float bloomMaxDeg;
    float bloomRecoverDegPerSec;
    float engageRangeMaxM;
};

struct PvpRecoilState {
    float pitchClimbDeg = 0.0f;
    float yawKickDeg = 0.0f;
    float bloomDeg = 0.0f;
    float recoverDelaySec = 0.0f;
};

inline PvpGunplayTuning pvpGunplayTuning(WeaponArchetype kind) {
    switch (kind) {
    case WeaponArchetype::Smg:
        return { 0.16f, 4, 7, 0.58f, 2.4f, 1.5f, 7.5f, 0.50f, 0.65f, 4.5f, 3.2f, 16.0f, 0.40f, 2.2f, 3.8f, 34.0f };
    case WeaponArchetype::Shotgun:
        return { 0.90f, 1, 2, 0.72f, 3.0f, 1.4f, 7.5f, 1.60f, 0.70f, 5.0f, 2.5f, 14.0f, 0.60f, 2.0f, 3.2f, 24.0f };
    case WeaponArchetype::Sniper:
        return { 1.55f, 1, 1, 0.95f, 1.3f, 4.5f, 9.0f, 1.80f, 0.60f, 5.5f, 2.5f, 14.0f, 0.90f, 2.5f, 2.6f, 52.0f };
    case WeaponArchetype::Pistol:
        return { 0.34f, 2, 4, 0.60f, 2.1f, 1.3f, 7.5f, 0.85f, 0.45f, 5.0f, 2.4f, 16.0f, 0.45f, 2.0f, 3.8f, 32.0f };
    case WeaponArchetype::Rifle:
    default:
        return { 0.20f, 3, 5, 0.64f, 1.7f, 1.9f, 7.5f, 0.70f, 0.55f, 5.5f, 3.0f, 15.0f, 0.45f, 2.2f, 3.5f, 44.0f };
    }
}

constexpr float kPvpAimHeightM = 0.62f;

inline float computePvpAimHeightOffset(float targetDistM, float verticalJitterSigned) {
    if (!isfinite(targetDistM) || targetDistM < 0.0f) targetDistM = 0.0f;
    if (!isfinite(verticalJitterSigned)) verticalJitterSigned = 0.0f;
    if (verticalJitterSigned > 1.0f) verticalJitterSigned = 1.0f;
    if (verticalJitterSigned < -1.0f) verticalJitterSigned = -1.0f;
    return kPvpAimHeightM + verticalJitterSigned * 0.08f;
}

inline void decayPvpRecoil(PvpRecoilState& state, WeaponArchetype kind, float dt) {
    if (!isfinite(dt) || dt <= 0.0f) return;
    const PvpGunplayTuning t = pvpGunplayTuning(kind);
    const float hold = fminf(dt, state.recoverDelaySec);
    state.recoverDelaySec -= hold;
    dt -= hold;
    if (!isfinite(state.pitchClimbDeg) || state.pitchClimbDeg < 0.0f) state.pitchClimbDeg = 0.0f;
    state.pitchClimbDeg -= t.recoilRecoverDegPerSec * dt;
    if (state.pitchClimbDeg < 0.0f) state.pitchClimbDeg = 0.0f;

    if (!isfinite(state.yawKickDeg)) state.yawKickDeg = 0.0f;
    const float yawStep = t.recoilRecoverDegPerSec * 0.75f * dt;
    if (state.yawKickDeg > yawStep) state.yawKickDeg -= yawStep;
    else if (state.yawKickDeg < -yawStep) state.yawKickDeg += yawStep;
    else state.yawKickDeg = 0.0f;

    if (!isfinite(state.bloomDeg) || state.bloomDeg < 0.0f) state.bloomDeg = 0.0f;
    state.bloomDeg -= t.bloomRecoverDegPerSec * dt;
    if (state.bloomDeg < 0.0f) state.bloomDeg = 0.0f;
}

inline float computePvpEffectiveSpreadDeg(WeaponArchetype kind, float skillSpreadScale,
                                          float horizSpeedMps, bool airborne,
                                          const PvpRecoilState& recoil) {
    const PvpGunplayTuning t = pvpGunplayTuning(kind);
    if (!isfinite(skillSpreadScale) || skillSpreadScale < 0.5f) skillSpreadScale = 1.0f;
    if (skillSpreadScale > 2.0f) skillSpreadScale = 2.0f;
    if (!isfinite(horizSpeedMps) || horizSpeedMps < 0.0f) horizSpeedMps = 0.0f;
    const float bloom = (isfinite(recoil.bloomDeg) && recoil.bloomDeg > 0.0f) ? recoil.bloomDeg : 0.0f;
    float moveFrac = horizSpeedMps / 3.0f;
    if (moveFrac > 1.0f) moveFrac = 1.0f;
    float spread = t.standSpreadDeg * skillSpreadScale + t.moveSpreadAddDeg * moveFrac + bloom;
    if (airborne) spread += t.airborneSpreadAddDeg;
    return spread;
}

inline void applyPvpShotRecoil(PvpRecoilState& state, WeaponArchetype kind, float yawSignSigned) {
    const PvpGunplayTuning t = pvpGunplayTuning(kind);
    if (!isfinite(yawSignSigned)) yawSignSigned = 0.0f;
    if (yawSignSigned > 1.0f) yawSignSigned = 1.0f;
    if (yawSignSigned < -1.0f) yawSignSigned = -1.0f;
    if (!isfinite(state.pitchClimbDeg) || state.pitchClimbDeg < 0.0f) state.pitchClimbDeg = 0.0f;
    if (!isfinite(state.yawKickDeg)) state.yawKickDeg = 0.0f;
    if (!isfinite(state.bloomDeg) || state.bloomDeg < 0.0f) state.bloomDeg = 0.0f;

    // Retain kick between automatic rounds, then recover during the burst pause.
    state.recoverDelaySec = fminf(0.28f, t.fireIntervalSec + 0.04f);
    state.pitchClimbDeg += t.recoilPitchKickDeg;
    if (state.pitchClimbDeg > t.recoilMaxPitchDeg) state.pitchClimbDeg = t.recoilMaxPitchDeg;

    state.yawKickDeg += yawSignSigned * t.recoilYawKickDeg;
    if (state.yawKickDeg > t.recoilMaxYawDeg) state.yawKickDeg = t.recoilMaxYawDeg;
    if (state.yawKickDeg < -t.recoilMaxYawDeg) state.yawKickDeg = -t.recoilMaxYawDeg;

    state.bloomDeg += t.bloomPerShotDeg;
    if (state.bloomDeg > t.bloomMaxDeg) state.bloomDeg = t.bloomMaxDeg;
}

inline bool shouldBotFireTarget(int /*mode*/, int targetSeat, bool hasLos) {
    return targetSeat >= 0 && hasLos;
}

struct MoveSyncPayload {
    float pos[3];
    float charRot[3];
    float unitVel[3];
    float unitAccel[3];
    float camRot[3];
};

inline float wrapYaw0To360(float deg) {
    float r = fmodf(deg, 360.0f);
    if (r < 0.0f) r += 360.0f;
    return r;
}

// Retail Msg 2100 field layout verified from patrix_md.dll 0x100E64B5..0x100E6617 & 0x1002DF30:
//   +20: pos[3], +32: charRot[3] (deg), +44: unitVel[3] (m/s / 50), +56: unitAccel[3] (m/s^2 / 50), +68: camRot[3]
inline MoveSyncPayload packMoveSyncPayload(float px, float py, float pz,
                                           float vx, float vy, float vz,
                                           float pitchDeg, float yawDeg, bool airborne) {
    MoveSyncPayload out = {};
    out.pos[0] = px; out.pos[1] = py; out.pos[2] = pz;
    out.charRot[0] = 0.0f; out.charRot[1] = wrapYaw0To360(yawDeg); out.charRot[2] = 0.0f;
    out.unitVel[0] = vx / kUnitVelocityScale;
    out.unitVel[1] = vy / kUnitVelocityScale;
    out.unitVel[2] = vz / kUnitVelocityScale;
    out.unitAccel[0] = 0.0f;
    out.unitAccel[1] = airborne ? (-20.0f / kUnitVelocityScale) : 0.0f;
    out.unitAccel[2] = 0.0f;
    out.camRot[0] = pitchDeg; out.camRot[1] = yawDeg; out.camRot[2] = 0.0f;
    return out;
}

// Verified retail native weapon indices (0..199) from shop_catalog.h.
inline constexpr int kBotPrimaryPool[] = {
    6,   // 步枪·01
    1,   // 冲锋枪·01
    9,   // 步枪·惊雷
    14,  // 霰弹枪·01
    3,   // 冲锋枪·蛮牛
    11,  // 步枪·霹雳
    24,  // 狙击枪·战神
    5,   // 冲锋枪·灵猴
    17,  // 霰弹枪·狂沙
    13,  // 步枪·暴雨
    25,  // 狙击枪·战圣
    18,  // 霰弹枪·爆裂
};
inline constexpr int kBotSidearmPool[] = { 0, 80 }; // 手枪, 沙漠之鹰
inline constexpr int kBotMeleeIndex = 20;           // 战术刀
inline constexpr int kBotGrenadeIndex = 19;         // 手榴弹

// Verified retail character avatars from native_shop_catalog.h.
inline constexpr DWORD kBotAvatarPool[] = {
    110019999, 120019999, 150179999, 110049999, 120039999,
    110089999, 120069999, 110139999, 120089999, 110159999,
    120119999, 110169999, 120149999, 110229999, 120199999,
};

inline bool isBotCatalogWeaponIndex(int index) {
    if (index == kBotMeleeIndex || index == kBotGrenadeIndex) return true;
    for (int v : kBotPrimaryPool) if (v == index) return true;
    for (int v : kBotSidearmPool) if (v == index) return true;
    return false;
}

inline WeaponArchetype weaponArchetypeForIndex(int index) {
    if (index == 1 || index == 3 || index == 5) return WeaponArchetype::Smg;
    if (index == 14 || index == 17 || index == 18) return WeaponArchetype::Shotgun;
    if (index == 24 || index == 25) return WeaponArchetype::Sniper;
    if (index == 0 || index == 80 || index == 21 || index == 23) return WeaponArchetype::Pistol;
    return WeaponArchetype::Rifle;
}

inline std::string toCp936(const std::wstring& wideText) {
    int n = WideCharToMultiByte(936, 0, wideText.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return "AI";
    std::string out((size_t)n - 1, '\0');
    WideCharToMultiByte(936, 0, wideText.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

inline bool isBotSupportedMode(int mode) {
    return mode == 0 || mode == 4 || mode == 5 || mode == 6;
}

struct MatchRosterPlan {
    int mode = 0;
    DWORD humanMask = 0;
    DWORD botMask = 0;
    DWORD fullMask = 0;
    int totalPlayers = 0;
    int humanCount = 0;
    int botCount = 0;
    int team[kMaxMatchPlayers] = {};
    DWORD roleId[kMaxMatchPlayers] = {};
    DWORD avatar[kMaxMatchPlayers] = {};
    int weapons[kMaxMatchPlayers][4] = {};
    std::wstring name[kMaxMatchPlayers];
};

inline MatchRosterPlan buildRosterPlan(int mode, DWORD humanMask, int requestedTotalPlayers) {
    MatchRosterPlan plan;
    plan.mode = mode;
    humanMask &= 0xFu;
    if (!humanMask) humanMask = 1u;
    plan.humanMask = humanMask;
    plan.fullMask = humanMask;

    int team0 = 0, team1 = 0;
    for (int s = 0; s < kMaxMatchPlayers; ++s) {
        if (humanMask & (1u << s)) {
            ++plan.humanCount;
            if ((s % 2) == 0) ++team0;
            else ++team1;
        }
        plan.team[s] = mode == 6 ? 0 : ((mode == 4) ? s : (s % 2));
    }
    plan.totalPlayers = plan.humanCount;

    if (!isBotSupportedMode(mode)) return plan;
    if (requestedTotalPlayers < 2) return plan;
    if (requestedTotalPlayers > kMaxMatchPlayers) requestedTotalPlayers = kMaxMatchPlayers;
    int effectiveTarget = requestedTotalPlayers;
    // Prevent a same-team AutoBot=1 room (e.g. 2 humans on seats 0 & 2 with only 2 open slots)
    // from launching 2v0 with zero opponents; add balanced opposing bots up to capacity.
    if (mode != 4 && mode != 6 && ((team0 > 0 && team1 == 0) || (team1 > 0 && team0 == 0))) {
        int minBalanced = plan.humanCount * 2;
        if (minBalanced > kMaxMatchPlayers) minBalanced = kMaxMatchPlayers;
        if (effectiveTarget < minBalanced) effectiveTarget = minBalanced;
    }
    if (effectiveTarget <= plan.humanCount) return plan;

    int needed = effectiveTarget - plan.humanCount;
    int botSeq = 0;
    while (needed > 0) {
        int chosen = -1;
        if (mode == 4 || mode == 6) {
            for (int s = 0; s < kMaxMatchPlayers; ++s) {
                if (!(plan.fullMask & (1u << s))) { chosen = s; break; }
            }
        } else {
            const int wantParity = (team0 <= team1) ? 0 : 1;
            for (int s = wantParity; s < kMaxMatchPlayers; s += 2) {
                if (!(plan.fullMask & (1u << s))) { chosen = s; break; }
            }
            if (chosen < 0) {
                for (int s = 1 - wantParity; s < kMaxMatchPlayers; s += 2) {
                    if (!(plan.fullMask & (1u << s))) { chosen = s; break; }
                }
            }
        }
        if (chosen < 0) break;

        plan.fullMask |= (1u << chosen);
        plan.botMask |= (1u << chosen);
        ++plan.botCount;
        ++plan.totalPlayers;
        if ((chosen % 2) == 0) ++team0;
        else ++team1;

        ++botSeq;
        plan.team[chosen] = mode == 6 ? 0 : ((mode == 4) ? chosen : (chosen % 2));
        plan.roleId[chosen] = kBotRoleIdBase + (DWORD)chosen;
        plan.avatar[chosen] = kBotAvatarPool[(botSeq - 1) % _countof(kBotAvatarPool)];
        plan.weapons[chosen][0] = kBotPrimaryPool[(botSeq - 1) % _countof(kBotPrimaryPool)];
        plan.weapons[chosen][1] = kBotSidearmPool[(botSeq - 1) % _countof(kBotSidearmPool)];
        plan.weapons[chosen][2] = kBotMeleeIndex;
        plan.weapons[chosen][3] = kBotGrenadeIndex;
        plan.name[chosen] = (mode == 6 ? L"防卫队友-" : L"纸客AI-") + std::to_wstring(botSeq);
        --needed;
    }
    return plan;
}

// Pure coordinate & angular helpers (verified against patrix_md.dll / pvp_lifecycle_qa.h):
//   pitchDeg = -atan2f(dy, horizDist) * 57.2957795f  (negative looks up)
//   yawDeg   =  atan2f(dx, dz) * 57.2957795f         (0 = +Z, +90 = +X)
constexpr float kRadToDeg = 57.2957795f;
constexpr float kDegToRad = 0.0174532925f;

inline float wrapAngleDeg(float deg) {
    if (!isfinite(deg)) return 0.0f;
    deg = fmodf(deg, 360.0f);
    if (deg > 180.0f) deg -= 360.0f;
    else if (deg < -180.0f) deg += 360.0f;
    return deg;
}

inline float angleDeltaDeg(float fromDeg, float toDeg) {
    return wrapAngleDeg(toDeg - fromDeg);
}

inline float stepAngleDeg(float currentDeg, float targetDeg, float maxStepDeg) {
    float diff = angleDeltaDeg(currentDeg, targetDeg);
    if (diff > maxStepDeg) diff = maxStepDeg;
    else if (diff < -maxStepDeg) diff = -maxStepDeg;
    return wrapAngleDeg(currentDeg + diff);
}

inline void computeAimAngles(const float origin[3], const float target[3], float& pitchDeg, float& yawDeg) {
    float dx = target[0] - origin[0];
    float dy = target[1] - origin[1];
    float dz = target[2] - origin[2];
    float horiz = sqrtf(dx * dx + dz * dz);
    if (horiz < 0.0001f && fabsf(dy) < 0.0001f) {
        pitchDeg = 0.0f;
        yawDeg = 0.0f;
        return;
    }
    pitchDeg = -atan2f(dy, horiz) * kRadToDeg;
    if (pitchDeg > 68.0f) pitchDeg = 68.0f;
    if (pitchDeg < -68.0f) pitchDeg = -68.0f;
    yawDeg = atan2f(dx, dz) * kRadToDeg;
}

inline float evaluateTargetScore(float dist, bool hasLos, int targetHp, int targetCoins, bool coinMode, float idealDist) {
    if (!hasLos || targetHp <= 0 || dist < 0.01f || dist > 68.0f) return -1e9f;
    float score = 120.0f - dist * 1.4f;
    score -= fabsf(dist - idealDist) * 0.45f;
    if (targetHp < 60) score += 22.0f;
    if (coinMode && targetCoins > 0) score += (float)(targetCoins > 40 ? 40 : targetCoins) * 1.1f;
    return score;
}

// PVE teammate target scoring: focuses fire on damaged and lower-ID visible NPCs
// so high-HP Zodiac monsters are finished rather than chipped across the wave.
inline float evaluatePveNpcScore(float dist, bool hasLos, int targetHp, int npcId, float idealDist, int lockedNpcId) {
    if (!hasLos || targetHp <= 0 || dist < 0.01f || dist > 68.0f) return -1e9f;
    float score = 120.0f - dist * 1.1f - fabsf(dist - idealDist) * 0.25f;
    if (targetHp < 600) score += 35.0f;
    if (targetHp < 200) score += 25.0f;
    const int idBucket = (npcId >= 0 ? npcId : 0) % 64;
    score += 24.0f / (1.0f + (float)idBucket * 0.35f);
    if (npcId == lockedNpcId) score += 15.0f;
    return score;
}

// Verified CPlayerUnit movement animation enum values from patrix_md.dll 0x10020680..0x10020821.
inline BYTE computeMoveAnim(float vx, float vz, float yawDeg, bool airborne) {
    if (airborne) return 0x1A; // Jump / air
    float speedSq = vx * vx + vz * vz;
    if (speedSq < 0.16f) return 0x24; // Stand idle
    float rad = yawDeg * kDegToRad;
    float fwdX = sinf(rad), fwdZ = cosf(rad);
    float rightX = cosf(rad), rightZ = -sinf(rad);
    float fwdDot = vx * fwdX + vz * fwdZ;
    float rightDot = vx * rightX + vz * rightZ;
    if (fabsf(fwdDot) >= fabsf(rightDot)) {
        return fwdDot >= 0.0f ? (BYTE)0x1B : (BYTE)0x1C; // Forward / Backward
    }
    return rightDot >= 0.0f ? (BYTE)0x1D : (BYTE)0x1E;   // Strafe Right / Left
}

// Deterministic lightweight PRNG per bot (no CRT global state contention).
struct Rng {
    uint32_t state = 0x12345678u;
    uint32_t nextU32() {
        uint32_t x = state ? state : 0x9E3779B9u;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    float nextFloat01() {
        return (float)(nextU32() & 0xFFFFFFu) / 16777216.0f;
    }
    float nextSigned() {
        return nextFloat01() * 2.0f - 1.0f;
    }
};

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline bool validVec3(const Vec3& v) {
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z) &&
           fabsf(v.x) < 50000.0f && fabsf(v.y) < 50000.0f && fabsf(v.z) < 50000.0f;
}

inline float distXZ(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return sqrtf(dx * dx + dz * dz);
}

inline float dist3(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

constexpr float kSpawnBodySeparation = 1.65f;

inline bool spawnBodiesOverlap(const Vec3& a, const Vec3& b) {
    return fabsf(a.y - b.y) < 1.8f && distXZ(a, b) < kSpawnBodySeparation;
}

struct PortalLink {
    Vec3 source = {};
    Vec3 dest = {};
};

struct PveTowerInfo {
    Vec3 pos = {};
    int hp = 0;
    int maxHp = 0;
};

struct PveSupplyPickup {
    Vec3 pos = {};
    int kind = -1;
};

inline bool isPveAmmoPickupKind(int kind) {
    // Retail patrix_md.dll 0x2BB20 restores ammunition for kinds 2, 8 and 17.
    return kind == 2 || kind == 8 || kind == 17;
}

inline bool isPveHealthPickupKind(int kind) {
    // Retail patrix_md.dll 0x2BCBB restores health for kind 0.
    return kind == 0;
}

// Compute extra target priority for PVE NPCs threatening a living defense tower.
inline float computePveTowerThreatBonus(const Vec3& npcPos, const PveTowerInfo* towers, size_t towerCount) {
    if (!validVec3(npcPos) || !towers || towerCount == 0) return 0.0f;
    float bestBonus = 0.0f;
    for (size_t i = 0; i < towerCount; ++i) {
        if (towers[i].hp <= 0 || !validVec3(towers[i].pos)) continue;
        const float d = dist3(npcPos, towers[i].pos);
        if (d < 22.0f) {
            float bonus = (22.0f - d) * 2.2f;
            if (towers[i].maxHp > 0 && towers[i].hp * 2 < towers[i].maxHp) bonus += 16.0f;
            if (bonus > bestBonus) bestBonus = bonus;
        }
    }
    return bestBonus;
}

// Asymmetric vertical walkability predicate: actors can drop farther downward
// (e.g. Pisces elevator landing 69.5 -> 56.2 or upper deck -> lower deck) than
// they can climb upward on stairs/ramps (up to ~18.5m; sheer 36m cliffs require portals).
inline bool portalWalkReachable(const Vec3& from, const Vec3& to, float maxXZ,
                                float maxClimbUp = 18.5f, float maxDropDown = 42.0f) {
    if (!validVec3(from) || !validVec3(to)) return false;
    if (distXZ(from, to) > maxXZ) return false;
    const float dy = to.y - from.y;
    return dy <= maxClimbUp && dy >= -maxDropDown;
}

// Shortest-path (Dijkstra, up to 4 hops) portal router supporting arbitrary
// multi-palace, vertical elevator (Pisces 3-hop), sub-island (Sagittarius),
// long-corridor (Capricorn 146m), and cross-wing (Sky City) layouts.
// `canWalk(from, to, isToGoal)` lets live runtime plug in real ground-continuity
// probes while `canLinkPortal(u, v)` lets live runtime reuse a precomputed O(1)
// portal-to-portal reachability matrix.
template<class CanWalk, class CanLinkPortal>
inline int choosePortalForGoalGraph(const Vec3& pos, const Vec3& goal,
                                    const PortalLink* portals, size_t count,
                                    CanWalk canWalk, CanLinkPortal canLinkPortal,
                                    float directRange = 65.0f,
                                    int blockedPortalIdx = -1,
                                    const Vec3* avoidReturnDest = nullptr) {
    if (!portals || count == 0 || !validVec3(pos) || !validVec3(goal)) return -1;
    const size_t n = count < 64u ? count : 64u;
    const bool directPossible = canWalk(pos, goal, true);
    const float directCost = directPossible ? dist3(pos, goal) : 1e9f;
    // If already close and directly walkable on the same surface, walk directly.
    if (directPossible && directCost <= 24.0f && fabsf(goal.y - pos.y) <= 10.0f) return -1;

    constexpr float kPortalHopCost = 14.0f;
    float bestDist[64];
    int firstHop[64];
    int hopCount[64];
    bool visited[64];
    for (size_t i = 0; i < n; ++i) {
        bestDist[i] = 1e9f;
        firstHop[i] = -1;
        hopCount[i] = 0;
        visited[i] = false;
    }

    for (size_t i = 0; i < n; ++i) {
        if ((int)i == blockedPortalIdx) continue;
        if (!validVec3(portals[i].source) || !validVec3(portals[i].dest)) continue;
        if (avoidReturnDest && validVec3(*avoidReturnDest) && dist3(portals[i].dest, *avoidReturnDest) < 5.0f) {
            continue;
        }
        if (!canWalk(pos, portals[i].source, false)) continue;
        const float cost = dist3(pos, portals[i].source) + kPortalHopCost;
        if (cost < bestDist[i]) {
            bestDist[i] = cost;
            firstHop[i] = (int)i;
            hopCount[i] = 1;
        }
    }

    for (size_t iter = 0; iter < n; ++iter) {
        int u = -1;
        float uCost = 1e9f;
        for (size_t i = 0; i < n; ++i) {
            if (!visited[i] && bestDist[i] < uCost) { uCost = bestDist[i]; u = (int)i; }
        }
        if (u < 0) break;
        visited[u] = true;
        if (hopCount[u] >= 4) continue;
        for (size_t v = 0; v < n; ++v) {
            if (visited[v] || (int)v == u) continue;
            if (!validVec3(portals[v].source) || !validVec3(portals[v].dest)) continue;
            if (!canLinkPortal((size_t)u, v)) continue;
            const float step = dist3(portals[u].dest, portals[v].source);
            const float cand = uCost + step + kPortalHopCost;
            if (cand < bestDist[v]) {
                bestDist[v] = cand;
                firstHop[v] = firstHop[u];
                hopCount[v] = hopCount[u] + 1;
            }
        }
    }

    int chosenPortal = -1;
    float chosenTotal = directPossible ? (directCost - 12.0f) : 1e9f;
    // Preserve directRange shortcut when direct walk is already within directRange.
    if (directPossible && directCost <= directRange && fabsf(goal.y - pos.y) <= 18.0f) {
        chosenTotal = directCost - 25.0f;
    }
    for (size_t i = 0; i < n; ++i) {
        if (firstHop[i] < 0 || bestDist[i] >= 1e8f) continue;
        if (!canWalk(portals[i].dest, goal, true)) continue;
        const float total = bestDist[i] + dist3(portals[i].dest, goal);
        if (total < chosenTotal) {
            chosenTotal = total;
            chosenPortal = firstHop[i];
        }
    }
    return chosenPortal;
}

template<class CanWalk>
inline int choosePortalForGoalEx(const Vec3& pos, const Vec3& goal,
                                 const PortalLink* portals, size_t count,
                                 CanWalk canWalk, float directRange = 65.0f,
                                 int blockedPortalIdx = -1,
                                 const Vec3* avoidReturnDest = nullptr) {
    return choosePortalForGoalGraph(
        pos, goal, portals, count, canWalk,
        [&](size_t u, size_t v) { return canWalk(portals[u].dest, portals[v].source, false); },
        directRange, blockedPortalIdx, avoidReturnDest);
}

// Pure-geometry overload retained for isolated unit tests and default callers.
inline int choosePortalForGoal(const Vec3& pos, const Vec3& goal, const PortalLink* portals, size_t count, float directRange = 65.0f) {
    return choosePortalForGoalEx(pos, goal, portals, count,
        [directRange](const Vec3& a, const Vec3& b, bool isToGoal) {
            const float maxXZ = isToGoal ? (directRange > 85.0f ? directRange : 85.0f) : 52.0f;
            const float maxDrop = isToGoal ? 42.0f : 22.0f;
            return portalWalkReachable(a, b, maxXZ, 18.5f, maxDrop);
        }, directRange, -1, nullptr);
}

// Pick the active PVE teammate objective (extended multi-palace + tower-threat aware version).
template<class SameIslandFn>
inline bool selectPveObjectiveGoalEx(
    const Vec3& botPos,
    int botSeat,
    const Vec3* humans, size_t humanCount,
    const Vec3* npcs, size_t npcCount,
    const PveTowerInfo* towers, size_t towerCount,
    SameIslandFn sameIsland,
    Vec3& outGoal, bool& outCombatAdvance) {
    outCombatAdvance = false;
    if (!validVec3(botPos)) return false;

    // 1. Prioritize NPCs on the bot's CURRENT reachable island (favoring those closest to a living tower).
    float bestLocalNpcCost = 1e9f;
    Vec3 bestLocalNpc = {};
    bool foundLocalNpc = false;
    for (size_t i = 0; i < npcCount; ++i) {
        if (!validVec3(npcs[i])) continue;
        if (!sameIsland(botPos, npcs[i])) continue;
        const float d = dist3(botPos, npcs[i]);
        const float threat = computePveTowerThreatBonus(npcs[i], towers, towerCount);
        const float cost = d + (float)(i < 16 ? i : 16) * 1.2f - threat * 0.9f;
        if (cost < bestLocalNpcCost) { bestLocalNpcCost = cost; bestLocalNpc = npcs[i]; foundLocalNpc = true; }
    }
    if (foundLocalNpc) { outGoal = bestLocalNpc; outCombatAdvance = true; return true; }

    // 2. When no NPCs are on our island, evaluate global active NPCs & threatened towers.
    if (npcCount > 0) {
        // Cluster active NPCs into up to 8 distinct combat fronts (~55m radius) so
        // 15 AI teammates can defend multiple simultaneously attacked palaces instead
        // of leaving a second palace tower unguarded.
        struct Front {
            Vec3 target = {};
            float priority = -1e9f;
            int count = 0;
        };
        Front fronts[8] = {};
        size_t frontCount = 0;
        for (size_t n = 0; n < npcCount; ++n) {
            if (!validVec3(npcs[n])) continue;
            const float threat = computePveTowerThreatBonus(npcs[n], towers, towerCount);
            size_t slot = frontCount;
            for (size_t f = 0; f < frontCount; ++f) {
                if (distXZ(fronts[f].target, npcs[n]) <= 55.0f && fabsf(fronts[f].target.y - npcs[n].y) <= 40.0f) {
                    slot = f;
                    break;
                }
            }
            if (slot == frontCount) {
                if (frontCount >= 8) continue;
                fronts[frontCount].target = npcs[n];
                fronts[frontCount].priority = threat;
                fronts[frontCount].count = 1;
                ++frontCount;
            } else {
                ++fronts[slot].count;
                if (threat > fronts[slot].priority) {
                    fronts[slot].priority = threat;
                    fronts[slot].target = npcs[n];
                }
            }
        }
        // Sort fronts by threat priority descending (most endangered tower first).
        for (size_t i = 0; i < frontCount; ++i) {
            for (size_t j = i + 1; j < frontCount; ++j) {
                if (fronts[j].priority > fronts[i].priority ||
                    (fronts[j].priority == fronts[i].priority && fronts[j].count > fronts[i].count)) {
                    Front tmp = fronts[i]; fronts[i] = fronts[j]; fronts[j] = tmp;
                }
            }
        }

        // If a living human is actively engaged on an island with NPCs, support them
        // unless another front has urgent tower threat (priority >= 25) and our seat
        // is assigned to respond to that urgent front.
        const bool urgentTowerElsewhere = (frontCount > 0 && fronts[0].priority >= 25.0f);
        if (!urgentTowerElsewhere || (botSeat >= 0 && (botSeat % 3) == 0)) {
            float bestEngagedHumanDist = 1e9f;
            Vec3 bestEngagedHuman = {};
            bool foundEngagedHuman = false;
            for (size_t h = 0; h < humanCount; ++h) {
                if (!validVec3(humans[h])) continue;
                bool nearNpc = false;
                for (size_t n = 0; n < npcCount; ++n) {
                    if (validVec3(npcs[n]) && sameIsland(humans[h], npcs[n])) {
                        nearNpc = true;
                        break;
                    }
                }
                if (!nearNpc) continue;
                const float d = dist3(botPos, humans[h]);
                if (d < bestEngagedHumanDist) { bestEngagedHumanDist = d; bestEngagedHuman = humans[h]; foundEngagedHuman = true; }
            }
            if (foundEngagedHuman) { outGoal = bestEngagedHuman; return true; }
        }

        if (frontCount == 1) {
            outGoal = fronts[0].target;
            outCombatAdvance = true;
            return true;
        }
        if (frontCount > 1) {
            // Send ~2/3 of teammates to the highest-priority front and distribute the
            // remaining ~1/3 deterministically across secondary active fronts.
            const size_t bucket = (botSeat >= 0) ? (size_t)botSeat : 0u;
            size_t chosenFront = 0;
            if ((bucket % 3u) == 2u) {
                chosenFront = 1u + ((bucket / 3u) % (frontCount - 1u));
            }
            outGoal = fronts[chosenFront].target;
            outCombatAdvance = true;
            return true;
        }
    }

    // 3. No living NPCs: escort nearest living human.
    float nearestHumanDist = 1e9f;
    bool foundHuman = false;
    for (size_t h = 0; h < humanCount; ++h) {
        if (!validVec3(humans[h])) continue;
        const float d = dist3(botPos, humans[h]);
        if (d < nearestHumanDist) { nearestHumanDist = d; outGoal = humans[h]; foundHuman = true; }
    }
    if (foundHuman) return true;

    // 4. All humans down: defend nearest surviving tower.
    float nearestTowerDist = 1e9f;
    bool foundTower = false;
    for (size_t t = 0; t < towerCount; ++t) {
        if (towers[t].hp <= 0 || !validVec3(towers[t].pos)) continue;
        const float d = dist3(botPos, towers[t].pos);
        if (d < nearestTowerDist) { nearestTowerDist = d; outGoal = towers[t].pos; foundTower = true; }
    }
    return foundTower;
}

// Backward-compatible wrapper preserving the existing 8-argument unit-test signature.
inline bool selectPveObjectiveGoal(
    const Vec3& botPos,
    const Vec3* humans, size_t humanCount,
    const Vec3* npcs, size_t npcCount,
    const Vec3* towers, size_t towerCount,
    Vec3& outGoal, bool& outCombatAdvance) {
    PveTowerInfo info[32] = {};
    const size_t tCount = towerCount < 32u ? towerCount : 32u;
    for (size_t i = 0; i < tCount; ++i) {
        info[i].pos = towers[i];
        info[i].hp = 1000;
        info[i].maxHp = 1000;
    }
    return selectPveObjectiveGoalEx(
        botPos, 0, humans, humanCount, npcs, npcCount, info, tCount,
        [](const Vec3& a, const Vec3& b) {
            return dist3(a, b) <= 75.0f && fabsf(b.y - a.y) <= 18.0f;
        },
        outGoal, outCombatAdvance);
}

// Progressive multi-tier safe spawn search:
//  Tier 0: ideal open-area rings (2.4..6.9m, 1.65m separation)
//  Tier 1: narrow bridge/ramp rings (1.8..12.0m, 1.35m separation)
//  Tier 2: crowded/tight platform rings (1.2..16.0m, 1.00m separation)
template<class ValidateTier>
bool findTeammateSpawnTiered(const Vec3& anchor, int seat, Vec3& result, ValidateTier validateTier, int* outTier = nullptr) {
    if (!validVec3(anchor)) return false;
    static constexpr float kTier0Radii[] = { 2.4f, 3.9f, 5.4f, 6.9f };
    static constexpr float kTier1Radii[] = { 1.8f, 3.0f, 4.5f, 6.0f, 8.0f, 10.0f, 12.0f };
    static constexpr float kTier2Radii[] = { 1.2f, 2.0f, 3.0f, 4.2f, 5.5f, 7.5f, 10.0f, 13.0f, 16.0f };
    struct TierSpec { const float* radii; size_t count; int samples; };
    const TierSpec tiers[3] = {
        { kTier0Radii, _countof(kTier0Radii), 24 },
        { kTier1Radii, _countof(kTier1Radii), 24 },
        { kTier2Radii, _countof(kTier2Radii), 32 },
    };
    for (int tier = 0; tier < 3; ++tier) {
        const float step = 6.28318531f / (float)tiers[tier].samples;
        for (size_t ring = 0; ring < tiers[tier].count; ++ring) {
            const float radius = tiers[tier].radii[ring];
            for (int sample = 0; sample < tiers[tier].samples; ++sample) {
                const float angle = (float)seat * 2.39996323f + (float)sample * step;
                Vec3 candidate = { anchor.x + sinf(angle) * radius, anchor.y, anchor.z + cosf(angle) * radius };
                if (validateTier(candidate, tier)) {
                    result = candidate;
                    if (outTier) *outTier = tier;
                    return true;
                }
            }
        }
    }
    return false;
}

// Search from the player's neighbourhood outwards. The native validator adjusts
// the floor height and rejects walls, ledges and occupied character footprints.
template<class Validate>
bool findTeammateSpawn(const Vec3& anchor, int seat, Vec3& result, Validate validate) {
    if (!validVec3(anchor)) return false;
    for (int ring = 0; ring < 4; ++ring) {
        float radius = 2.4f + 1.5f * (float)ring;
        for (int sample = 0; sample < 24; ++sample) {
            float angle = (float)seat * 2.39996323f + (float)sample * (6.28318531f / 24.0f);
            Vec3 candidate = {anchor.x + sinf(angle) * radius, anchor.y, anchor.z + cosf(angle) * radius};
            if (validate(candidate)) { result = candidate; return true; }
        }
    }
    return false;
}

inline bool spawnBodiesOverlapWithSeparation(const Vec3& a, const Vec3& b, float minSeparation) {
    return fabsf(a.y - b.y) < 1.8f && distXZ(a, b) < minSeparation;
}

inline bool weaponHasUsableAmmo(int magAmmo, int reserveAmmo) {
    return (magAmmo > 0) || (reserveAmmo > 0) || (magAmmo < 0 && reserveAmmo < 0);
}

// Pick the highest-priority combat weapon slot that still has usable ammo.
// Falls back to sidearm (1) when primary (0) is dry, and melee (2) when both are dry.
inline int chooseBestCombatSlot(int slot0Mag, int slot0Res, bool hasSlot1, int slot1Mag, int slot1Res, bool hasSlot2) {
    if (weaponHasUsableAmmo(slot0Mag, slot0Res)) return 0;
    if (hasSlot1 && weaponHasUsableAmmo(slot1Mag, slot1Res)) return 1;
    if (hasSlot2) return 2;
    return 0;
}

struct MotionStepResult {
    Vec3 pos = {};
    Vec3 vel = {};
    bool airborne = false;
    bool horizontalAccepted = false;
};

// Decoupled horizontal + vertical gravity integration so airborne bots always finish
// jump arcs cleanly even when stepping onto 1.2m-1.5m ledges or hitting a wall mid-air.
inline MotionStepResult integrateBotMotion(
    const Vec3& pos, const Vec3& vel, bool airborne,
    float vx, float vz, float dt,
    bool wallBlockedAirborne,
    bool hasNextGround, float nextGroundY,
    bool hasCurGround, float curGroundY) {
    MotionStepResult out;
    out.pos = pos;
    out.vel = vel;
    // Native spawn markers may be above the floor. A short floor probe missing
    // beneath such a marker must start a fall, rather than freeze a grounded bot
    // forever with horizontal motion rejected (Coin scene 0's 7.8m marker).
    if (!airborne && (!hasCurGround || pos.y > curGroundY + 0.25f)) airborne = true;
    out.airborne = airborne;
    float nextY = pos.y;
    float nextVy = vel.y;
    if (airborne) {
        nextVy -= 20.0f * dt;
        nextY = pos.y + nextVy * dt;
    }
    const float maxStepUp = airborne ? 0.35f : 1.20f;
    const bool canAdvanceHoriz = !wallBlockedAirborne && hasNextGround && (nextGroundY - nextY <= maxStepUp);
    if (canAdvanceHoriz) {
        out.pos.x = pos.x + vx * dt;
        out.pos.z = pos.z + vz * dt;
        out.vel.x = vx;
        out.vel.z = vz;
        out.horizontalAccepted = true;
        if (airborne || nextY > nextGroundY + 0.25f) {
            if (!airborne) {
                nextVy -= 20.0f * dt;
                nextY = pos.y + nextVy * dt;
            }
            if (nextY <= nextGroundY) {
                out.pos.y = nextGroundY;
                out.vel.y = 0.0f;
                out.airborne = false;
            } else {
                out.pos.y = nextY;
                out.vel.y = nextVy;
                out.airborne = true;
            }
        } else {
            out.pos.y = nextGroundY;
            out.vel.y = 0.0f;
            out.airborne = false;
        }
    } else {
        out.vel.x = 0.0f;
        out.vel.z = 0.0f;
        out.horizontalAccepted = false;
        if (airborne) {
            if (hasCurGround && nextY <= curGroundY) {
                out.pos.y = curGroundY;
                out.vel.y = 0.0f;
                out.airborne = false;
            } else {
                out.pos.y = nextY;
                out.vel.y = nextVy;
                out.airborne = true;
            }
        }
    }
    return out;
}

// Patrix native paper-glide physics for crossing elevated portal moats (e.g.
// Cancer's 6.5m moat to its floating portal pillar, and Pisces's 36m glide from
// tele_Pisces y=69.53 onto Pisces_top y=54.81). Strictly respects wall collision
// and lands cleanly on any encountered solid floor.
inline MotionStepResult integrateBotGlide(
    const Vec3& pos, const Vec3& vel, const Vec3& target,
    float vx, float vz, float dt,
    bool wallBlockedAirborne,
    bool hasNextGround, float nextGroundY,
    bool hasCurGround, float curGroundY) {
    MotionStepResult out;
    out.pos = pos;
    out.vel = vel;
    out.airborne = true;
    if (!validVec3(pos) || !validVec3(target) || !isfinite(dt) || dt <= 0.0f ||
        !isfinite(vx) || !isfinite(vz) || !isfinite(vel.y)) {
        out.vel = { 0.0f, 0.0f, 0.0f };
        out.horizontalAccepted = false;
        return out;
    }
    float nextVy = vel.y;
    if (nextVy > 0.0f) {
        nextVy -= 20.0f * dt;
    } else {
        const float remHoriz = distXZ(pos, target);
        const float horizSpeed = sqrtf(vx * vx + vz * vz);
        const float eta = (horizSpeed > 0.5f) ? (remHoriz / horizSpeed) : 0.5f;
        const float targetFloorY = target.y - 1.15f;
        float desiredVy = (eta > 0.25f) ? ((targetFloorY - pos.y) / eta) : -2.5f;
        if (desiredVy > -0.15f) desiredVy = -0.15f;
        if (desiredVy < -3.8f) desiredVy = -3.8f;
        nextVy = desiredVy;
    }
    const float nextY = pos.y + nextVy * dt;
    if (!wallBlockedAirborne) {
        out.pos.x = pos.x + vx * dt;
        out.pos.z = pos.z + vz * dt;
        out.vel.x = vx;
        out.vel.z = vz;
        out.horizontalAccepted = true;
        if (hasNextGround && nextY <= nextGroundY) {
            out.pos.y = nextGroundY;
            out.vel.y = 0.0f;
            out.airborne = false;
        } else {
            out.pos.y = nextY;
            out.vel.y = nextVy;
            out.airborne = true;
        }
    } else {
        out.vel.x = 0.0f;
        out.vel.z = 0.0f;
        out.horizontalAccepted = false;
        if (hasCurGround && nextY <= curGroundY) {
            out.pos.y = curGroundY;
            out.vel.y = 0.0f;
            out.airborne = false;
        } else {
            out.pos.y = nextY;
            out.vel.y = nextVy;
            out.airborne = true;
        }
    }
    return out;
}

// Verified against patrix_md.dll 0x10018570 (StartTeleport): retail checks
// dist3Sq(playerPos, portalPos) < 3.0f (dist3 < 1.73205m). Using 2.96f stays
// strictly inside 3.0f while maximizing reach around portal pedestals & Pisces_top (dy=1.49m).
constexpr float kRetailPortalTriggerDistSq = 3.0f;
inline bool isWithinPortalTriggerVolume(const Vec3& botPos, const Vec3& portalPos) {
    if (!validVec3(botPos) || !validVec3(portalPos)) return false;
    const float dx = botPos.x - portalPos.x;
    const float dy = botPos.y - portalPos.y;
    const float dz = botPos.z - portalPos.z;
    const float d2 = dx * dx + dy * dy + dz * dz;
    if (d2 <= 2.96f) return true;
    const float xz2 = dx * dx + dz * dz;
    return xz2 <= 0.45f * 0.45f && fabsf(dy) <= 1.70f;
}

// Authoritative human spawn/revival snapshot packet sent over the LAN relay
// alongside Msg 2101. Native CGameManager::CheckRespawn (patrix_md.dll 0x17C70)
// ticks deadTimer independently on each peer; a guest whose local timer expires
// slightly after the host would otherwise overwrite the host's safe spawn with
// a local random spawn point. Receiving PVPR aligns CheckRespawn immediately
// (or latches the snap until revival in round-based modes) and resets
// CPlayerMovement (0x2DC80) so local input never pulls back.
struct HumanSpawnSnapPacket {
    static constexpr DWORD kMagic = 0x52505650u; // 'PVPR'
    DWORD magic = kMagic;
    DWORD seat = 0;
    DWORD flags = 0; // bit 0: initial spawn
    float pos[3] = {};
    float pitchDeg = 0.0f;
    float yawDeg = 0.0f;
};

struct PendingVisibleSpawnSnap {
    bool active = false;
    bool initial = false;
    float pos[3] = {};
    float pitchDeg = 0.0f;
    float yawDeg = 0.0f;
    DWORD receivedTick = 0;
};

inline bool decodeHumanSpawnSnap(const BYTE* data, size_t size, DWORD humanMask, HumanSpawnSnapPacket& out, DWORD botMask = 0) {
    if (!data || size != sizeof(HumanSpawnSnapPacket)) return false;
    HumanSpawnSnapPacket pkt = {};
    memcpy(&pkt, data, sizeof(pkt));
    if (pkt.magic != HumanSpawnSnapPacket::kMagic) return false;
    if (pkt.seat >= (DWORD)kMaxMatchPlayers) return false;
    const DWORD allowedMask = (pkt.flags & 1u) ? (humanMask | botMask) : humanMask;
    if (!(allowedMask & (1u << pkt.seat))) return false;
    for (int i = 0; i < 3; ++i) {
        if (!isfinite(pkt.pos[i]) || fabsf(pkt.pos[i]) > 10000.0f) return false;
    }
    if (!isfinite(pkt.pitchDeg) || !isfinite(pkt.yawDeg)) return false;
    out = pkt;
    return true;
}

inline bool shouldForceVisibleRespawn(int mode, int life, bool pveHasLives, bool isInitial) {
    if (isInitial) return false;
    if (life != 2 && life != 3) return false;
    if (mode == 0 || mode == 3 || mode == 4) return true;
    if (mode == 6) return pveHasLives;
    return false;
}

// Retail CheckRespawn (0x17C70) also selects the visible scene sector via
// 0x15730. A later authority spawn snap can cross sectors without crossing a
// portal, leaving valid floor/walls culled as if the camera were outside.
inline void alignVisibleSpawnSector(BYTE* core, BYTE* visibleGm, BYTE* player, const float pos[3]) {
    if (!core || !visibleGm || !player || !*(BYTE*)(player + 320) || !pos) return;
    const Vec3 position = {pos[0], pos[1], pos[2]};
    if (!validVec3(position)) return;
    BYTE* unit = *(BYTE**)(player + 172);
    BYTE* node = unit ? *(BYTE**)(unit + 4) : nullptr;
    if (!node) return;
    BYTE* nearest = nullptr;
    float nearestSq = 12.0f * 12.0f;
    const DWORD arrays[][2] = {{0x5C,0x64}, {0x70,0x78}, {0x84,0x8C},
                              {0x98,0xA0}, {0xAC,0xB4}, {0xC0,0xC8}};
    for (const auto& offsets : arrays) {
        BYTE** points = *(BYTE***)(visibleGm + offsets[0]);
        DWORD count = *(DWORD*)(visibleGm + offsets[1]);
        if (!points || count > 128) continue;
        for (DWORD i = 0; i < count; ++i) {
            if (!points[i]) continue;
            Vec3 p = {};
            void** pointVt = *(void***)points[i];
            if (!pointVt) continue;
            ((Vec3* (__thiscall*)(void*, Vec3*))pointVt[116 / 4])(points[i], &p);
            if (!validVec3(p)) continue;
            const float dx = p.x - position.x, dy = p.y - position.y, dz = p.z - position.z;
            const float d2 = dx*dx + dy*dy + dz*dz;
            if (d2 < nearestSq) { nearestSq = d2; nearest = points[i]; }
        }
    }
    if (nearest) ((void (__thiscall*)(void*, void*, void*))(core + 0x15730))(visibleGm, nearest, node);
}

inline void applyVisiblePlayerSnap(BYTE* core, BYTE* visibleGm, BYTE* player,
                                   const float pos[3], float pitchDeg, float yawDeg) {
    if (!core || !player) return;
    DWORD deviceTime = 0;
    if (visibleGm) {
        BYTE* device = *(BYTE**)(visibleGm + 4);
        if (device) {
            void** devVt = *(void***)device;
            BYTE* timer = devVt ? ((BYTE* (__thiscall*)(void*))devVt[0x44 / 4])(device) : nullptr;
            void** timerVt = timer ? *(void***)timer : nullptr;
            if (timerVt) deviceTime = ((DWORD (__thiscall*)(void*))timerVt[4 / 4])(timer);
        }
    }
    *(float*)(player + 0x124) = pitchDeg;
    *(float*)(player + 0x128) = yawDeg;
    *(float*)(player + 0x12C) = 0.0f;
    ((int (__thiscall*)(void*, const float*, DWORD))(core + 0x264e0))(player, pos, deviceTime);
    if (BYTE* movement = *(BYTE**)(player + 0x34)) {
        ((void (__thiscall*)(void*, void*))(core + 0x2dc80))(movement, player);
    }
    alignVisibleSpawnSector(core, visibleGm, player, pos);
}

inline bool alignVisibleRespawnIfDead(BYTE* core, BYTE* visibleGm, int seat, bool isInitial) {
    if (!core || !visibleGm || seat < 0 || seat >= kMaxMatchPlayers) return false;
    BYTE* player = *(BYTE**)(visibleGm + 28 + seat * 4);
    BYTE* unit = player ? *(BYTE**)(player + 172) : nullptr;
    if (!unit) return false;
    const int life = *(int*)(unit + 128);
    const int gmMode = *(int*)(visibleGm + 0x168);
    bool pveHasLives = true;
    if (gmMode == 6) {
        BYTE* pve = *(BYTE**)(visibleGm + 24);
        int* encodedLives = pve ? *(int**)(pve + 20) : nullptr;
        pveHasLives = encodedLives && (~(*encodedLives) > 0);
    }
    if (!shouldForceVisibleRespawn(gmMode, life, pveHasLives, isInitial)) return false;
    *(float*)(player + 0xB4) = *(float*)(visibleGm + 0x198) + 0.01f;
    ((void (__thiscall*)(void*, void*))(core + 0x17c70))(visibleGm, player);
    return *(int*)(unit + 128) == 0;
}

inline bool applyAuthoritativeHumanSpawnSnap(BYTE* core, BYTE* visibleGm,
                                             const HumanSpawnSnapPacket& pkt,
                                             PendingVisibleSpawnSnap pending[kMaxMatchPlayers],
                                             DWORD nowTick) {
    if (!core || !visibleGm || pkt.seat >= (DWORD)kMaxMatchPlayers) return false;
    const int seat = (int)pkt.seat;
    const bool isInitial = (pkt.flags & 1u) != 0;
    BYTE* player = *(BYTE**)(visibleGm + 28 + seat * 4);
    BYTE* unit = player ? *(BYTE**)(player + 172) : nullptr;
    if (!unit) return false;
    alignVisibleRespawnIfDead(core, visibleGm, seat, isInitial);
    if (*(int*)(unit + 128) == 0) {
        applyVisiblePlayerSnap(core, visibleGm, player, pkt.pos, pkt.pitchDeg, pkt.yawDeg);
        if (pending) pending[seat].active = false;
        return true;
    }
    if (pending) {
        pending[seat].active = true;
        pending[seat].initial = isInitial;
        memcpy(pending[seat].pos, pkt.pos, sizeof(pkt.pos));
        pending[seat].pitchDeg = pkt.pitchDeg;
        pending[seat].yawDeg = pkt.yawDeg;
        pending[seat].receivedTick = nowTick;
    }
    return false;
}

inline void flushPendingVisibleSpawnSnaps(BYTE* core, BYTE* visibleGm,
                                          PendingVisibleSpawnSnap pending[kMaxMatchPlayers],
                                          DWORD nowTick, FILE* log = nullptr) {
    if (!core || !visibleGm || !pending) return;
    for (int seat = 0; seat < kMaxMatchPlayers; ++seat) {
        auto& item = pending[seat];
        if (!item.active) continue;
        if (nowTick - item.receivedTick > 3000u) {
            item.active = false;
            continue;
        }
        BYTE* player = *(BYTE**)(visibleGm + 28 + seat * 4);
        BYTE* unit = player ? *(BYTE**)(player + 172) : nullptr;
        if (!unit) { item.active = false; continue; }
        if (*(int*)(unit + 128) == 0) {
            applyVisiblePlayerSnap(core, visibleGm, player, item.pos, item.pitchDeg, item.yawDeg);
            item.active = false;
            if (log) {
                fprintf(log, "Deferred human spawn snap applied seat=%d pos=%.3f,%.3f,%.3f\n",
                        seat, item.pos[0], item.pos[1], item.pos[2]);
                fflush(log);
            }
        }
    }
}

// Engine-backed authority bot controller. Runs ONLY on the authoritative peer
// (solo host or LAN host). All movement, aim, shooting, reloading, and weapon
// switching are injected through retail CLogicManager handlers (0xB6E10 / 0xB70F0)
// so bullets, ColTexture hits, damage, kills, scoreboard, coins, and LAN replication
// run 100% natively.
class Controller {
    struct NativeRayLine { float sx, sy, sz, ex, ey, ez; };
    struct alignas(4) NativeRayHit {
        BYTE* hitNode;
        float hitPos[3];
        float extra[9];
        BYTE surfaceFlag;
        BYTE pad[11];
    };

    struct BotState {
        bool active = false;
        int seat = -1;
        int team = 0;
        WeaponArchetype primaryArchetype = WeaponArchetype::Rifle;
        Vec3 pos = {};
        Vec3 vel = {};
        float yawDeg = 0.0f;
        float pitchDeg = 0.0f;
        bool wasAlive = false;
        bool hasSyncedPos = false;
        bool airborne = false;

        int waypointIndex = -1;
        Vec3 moveGoal = {};
        bool hasMoveGoal = false;
        bool portalActive = false;
        bool wasChannelingTeleport = false;
        int portalIndex = -1;
        Vec3 portalSource = {};
        Vec3 portalDest = {};
        float portalStallTimer = 0.0f;
        int blockedPortalIndex = -1;
        float blockedPortalTimer = 0.0f;
        Vec3 recentReturnDest = {};
        float recentReturnTimer = 0.0f;
        float teleportCooldown = 0.0f;
        float goalTimer = 0.0f;
        bool seekingAmmo = false;
        bool seekingHealth = false;
        int lastSlot0Reserve = -1;

        Vec3 stuckAnchor = {};
        float stuckTimer = 0.0f;
        int stuckStreak = 0;
        float avoidYawOffsetDeg = 0.0f;
        float avoidTimer = 0.0f;
        float wallFollowSign = 1.0f;
        float wallFollowTimer = 0.0f;

        int targetSeat = -1;
        float targetScanTimer = 0.0f;
        float reactionTimer = 0.0f;
        float fireCooldown = 0.0f;
        int burstRemaining = 0;
        float reloadWait = 0.0f;
        float strafeSign = 1.0f;
        float strafeTimer = 0.0f;
        float skillTurnRate = 280.0f;
        float skillSpreadScale = 1.0f;
        PvpRecoilState pvpRecoil = {};
        float pvpAimOffsetY = kPvpAimHeightM;
        float jumpCooldown = 0.0f;
        float climbTargetY = 0.0f;
        bool climbingStep = false;
        bool gliding = false;
        Vec3 glideTarget = {};
        float glideTimer = 0.0f;
        Vec3 climbOutGoal = {};
        float climbOutTimer = 0.0f;
        float grenadeCooldown = 5.0f;
        float grenadeReturnTimer = 0.0f;
        int pendingGrenadeAmmoBefore = -1;
        float pendingGrenadeVerifyTimer = 0.0f;
        // Native roulette arithmetic, with no widget/child or human HUD.
        alignas(4) BYTE itemRoulette[0x150] = {};
        bool itemRollActive = false;
        bool itemRollStopped = false;
        float itemRollTime = 0.0f;
        float itemUseCooldown = 0.0f;
        Rng rng;

        unsigned long movesSent = 0;
        unsigned long shotsFired = 0;
        unsigned long reloadsSent = 0;
        unsigned long respawns = 0;
        unsigned long grenadesThrown = 0;
        unsigned long meleeSwings = 0;
        unsigned long jumpsTriggered = 0;
        unsigned long teleportsSent = 0;
        unsigned long ammoPickups = 0;
    };

    BYTE* core = nullptr;
    BYTE* logic = nullptr;
    BYTE* authority = nullptr;
    BYTE* visibleGm = nullptr;
    FILE* log = nullptr;
    MatchRosterPlan plan = {};
    int mode = 0;
    int itemMode = 0;
    bool initialized = false;
    bool resumeExistingActors = false;
    std::vector<Vec3> waypoints;
    std::vector<Vec3> itemWaypoints;
    struct NpcTarget { int id,hp;Vec3 position,aim; };
    std::vector<NpcTarget> npcTargets;
    std::vector<PortalLink> portals;
    std::vector<PveTowerInfo> pveTowers;
    int towerMaxHp[32] = {};
    std::vector<PveSupplyPickup> pvePickups;
    float pvePickupScanTimer = 0.0f;
    bool portalWalkMatrix[64][64] = {};
    size_t portalWalkMatrixCount = 0;
    uint32_t portalGraphHash = 0;
    BotState bots[kMaxMatchPlayers];
    bool humanWasAlive[kMaxMatchPlayers] = {};
    using HumanSpawnCallback = void (*)(const HumanSpawnSnapPacket&);
    HumanSpawnCallback onHumanSpawn = nullptr;
    LARGE_INTEGER qpcFreq = {};
    LARGE_INTEGER lastTickQpc = {};
    unsigned long totalTicks = 0;
    unsigned long totalRayCasts = 0;
#ifdef REBORN_AI_SPAWN_QA
    bool qaRespawnDamageApplied = false;
    int qaPalaceSweepStep = 0;
    float qaPalaceSweepTimer = 0.0f;
    Vec3 qaSweepStartPos[kMaxMatchPlayers] = {};
#endif

    static Vec3 readNodeWorldPos(BYTE* node) {
        Vec3 out = {};
        if (!node) return out;
        auto table = *(void***)node;
        if (!table) return out;
        float result[3] = {};
        ((float* (__thiscall*)(void*, float*))table[116 / 4])(node, result);
        out.x = result[0]; out.y = result[1]; out.z = result[2];
        return out;
    }

    static Vec3 readPlayerPos(BYTE* player) {
        if (!player) return {};
        BYTE* unit = *(BYTE**)(player + 172);
        BYTE* node = unit ? *(BYTE**)(unit + 4) : nullptr;
        return readNodeWorldPos(node);
    }

    void collectNpcTargets() {
        npcTargets.clear();
        BYTE* pve=*(BYTE**)(authority+24);
        BYTE** rows=pve?*(BYTE***)(pve+72):nullptr;
        DWORD count=pve?*(DWORD*)(pve+80):0;
        if(!rows || count>4096)return;
        for(DWORD i=0;i<count;++i){
            BYTE* wrapper=rows[i],*unit=wrapper?*(BYTE**)(wrapper+20):nullptr;
            BYTE* node=unit?*(BYTE**)(unit+4):nullptr;
            int* encoded=unit?*(int**)(unit+136):nullptr;
            if(!node || !encoded || ~*encoded<=0 || *(DWORD*)(wrapper+88)>65535)continue;
            NpcTarget target={(int)*(DWORD*)(wrapper+88),~*encoded,readNodeWorldPos(node),{}};
            if(!validVec3(target.position))continue;
            target.aim=target.position;target.aim.y+=0.7f;
            // Native CPlayerNode broadphase center, transformed into world space.
            if((BYTE*)(*(void***)node)[32/4]==core+0x71d80){
                const float* c=(const float*)(node+184),*m=(const float*)(node+24);
                target.aim={m[0]*c[0]+m[4]*c[1]+m[8]*c[2]+m[12],
                            m[1]*c[0]+m[5]*c[1]+m[9]*c[2]+m[13],
                            m[2]*c[0]+m[6]*c[1]+m[10]*c[2]+m[14]};
            }
            if(validVec3(target.aim))npcTargets.push_back(target);
        }
    }

    // Verified from patrix_md.dll 0x184A0..0x18516:
    //   authority+0x110 = patrix_teleport node array, +0x118 = count,
    //   portal+0xDC = enabled byte, portal+0xD0..0xD8 = destination Vec3.
    void collectPortals() {
        portals.clear();
        BYTE** nodes = *(BYTE***)(authority + 0x110);
        int count = *(int*)(authority + 0x118);
        if (!nodes || (uintptr_t)nodes < 0x10000u || count <= 0 || count > 64) return;
        uint32_t hash = 2166136261u;
        for (int i = 0; i < count; ++i) {
            BYTE* node = nodes[i];
            if (!node || (uintptr_t)node < 0x10000u) continue;
            if (*(BYTE*)(node + 0xDC) == 0) continue;
            Vec3 src = readNodeWorldPos(node);
            Vec3 dst = { *(float*)(node + 0xD0), *(float*)(node + 0xD4), *(float*)(node + 0xD8) };
            if (validVec3(src) && validVec3(dst)) {
                portals.push_back({ src, dst });
                const int sx = (int)(src.x * 10.0f), sy = (int)(src.y * 10.0f), sz = (int)(src.z * 10.0f);
                const int dx = (int)(dst.x * 10.0f), dy = (int)(dst.y * 10.0f), dz = (int)(dst.z * 10.0f);
                hash = (hash ^ (uint32_t)sx) * 16777619u;
                hash = (hash ^ (uint32_t)sy) * 16777619u;
                hash = (hash ^ (uint32_t)sz) * 16777619u;
                hash = (hash ^ (uint32_t)dx) * 16777619u;
                hash = (hash ^ (uint32_t)dy) * 16777619u;
                hash = (hash ^ (uint32_t)dz) * 16777619u;
            }
        }
        if (portals.size() != portalWalkMatrixCount || hash != portalGraphHash) {
            rebuildPortalWalkMatrix(hash);
        }
    }

    // Verified from offline_host.cpp:1329-1354:
    //   pve = *(BYTE**)(authority + 24), rows = *(BYTE***)(pve + 92), count = *(DWORD*)(pve + 100),
    //   tower = *(BYTE**)(rows[i] + 20) (ISceneNode*), hp = *(int*)(tower + 520).
    void collectPveTowers() {
        pveTowers.clear();
        BYTE* pve = *(BYTE**)(authority + 24);
        if (!pve || (uintptr_t)pve < 0x10000u) return;
        BYTE** rows = *(BYTE***)(pve + 92);
        DWORD count = *(DWORD*)(pve + 100);
        if (!rows || (uintptr_t)rows < 0x10000u || count > 32u) return;
        for (DWORD i = 0; i < count; ++i) {
            BYTE* row = rows[i];
            if (!row || (uintptr_t)row < 0x10000u) continue;
            BYTE* tower = *(BYTE**)(row + 20);
            if (!tower || (uintptr_t)tower < 0x10000u) continue;
            int hp = *(int*)(tower + 520);
            if (hp > towerMaxHp[i]) towerMaxHp[i] = hp;
            if (hp <= 0) continue;
            Vec3 pos = readNodeWorldPos(tower);
            if (validVec3(pos)) pveTowers.push_back({ pos, hp, towerMaxHp[i] });
        }
    }

    // Verified from gunplay_qa.h:361-418:
    //   scene = *(BYTE**)(authority + 8), root = vtable[156/4](scene), child list at node + 128,
    //   type = vtable[140/4](node) == 0x1000e, kind = *(int*)(node + 208),
    //   available = node[173] != 0, cooldown = *(float*)(node + 220).
    void collectPvePickups(float dt) {
        pvePickupScanTimer -= dt;
        if (pvePickupScanTimer > 0.0f) return;
        pvePickupScanTimer = 0.50f;
        pvePickups.clear();
        BYTE* scene = *(BYTE**)(authority + 8);
        if (!scene || (uintptr_t)scene < 0x10000u) return;
        void** sceneVt = *(void***)scene;
        if (!sceneVt || (uintptr_t)sceneVt < 0x10000u) return;
        BYTE* root = ((BYTE* (__thiscall*)(void*))sceneVt[156 / 4])(scene);
        if (!root || (uintptr_t)root < 0x10000u) return;
        std::vector<BYTE*> nodes;
        nodes.reserve(256);
        nodes.push_back(root);
        for (size_t i = 0; i < nodes.size() && i < 8192u; ++i) {
            BYTE* node = nodes[i];
            if (!node || (uintptr_t)node < 0x10000u) continue;
            void** vt = *(void***)node;
            if (!vt || (uintptr_t)vt < 0x10000u) continue;
            int type = ((int (__thiscall*)(void*))vt[140 / 4])(node);
            if (type == 0x1000e) {
                int kind = *(int*)(node + 208);
                float cooldown = *(float*)(node + 220);
                bool active = (node[173] != 0) && !(cooldown > 0.0f);
                if (active && (isPveAmmoPickupKind(kind) || isPveHealthPickupKind(kind))) {
                    Vec3 pos = readNodeWorldPos(node);
                    if (validVec3(pos) && pvePickups.size() < 128u) {
                        pvePickups.push_back({ pos, kind });
                    }
                }
            }
            BYTE* sentinel = node + 128;
            BYTE* link = *(BYTE**)sentinel;
            for (unsigned count = 0; link && (uintptr_t)link >= 0x10000u && link != sentinel && count < 8192u && nodes.size() < 8192u; ++count) {
                BYTE* child = *(BYTE**)(link + 8);
                if (child && (uintptr_t)child >= 0x10000u) nodes.push_back(child);
                link = *(BYTE**)link;
            }
        }
    }

    static bool readPlayerAlive(BYTE* player, int& outHp) {
        outHp = 0;
        if (!player) return false;
        BYTE* unit = *(BYTE**)(player + 172);
        if (!unit) return false;
        int life = *(int*)(unit + 0x80);
        int* hpEnc = *(int**)(unit + 0x84);
        if (!hpEnc) return false;
        outHp = ~(*hpEnc);
        return life != 2 && life != 3 && outHp > 0;
    }

    static int readPlayerCoins(BYTE* player) {
        if (!player) return 0;
        BYTE* role = *(BYTE**)(player + 56);
        int* coinEnc = role ? *(int**)(role + 136) : nullptr;
        return coinEnc ? ~(*coinEnc) : 0;
    }

    bool rayCastMap(const Vec3& start, const Vec3& end, Vec3& outHit, float& outDist) {
        float dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
        float maxDist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!isfinite(maxDist) || maxDist < 0.005f) return false;
        // Verified at patrix_md.dll 0x10016F25..0x10016F5A & 0x10024122..0x10024173:
        // RayCast expects { origin.xyz, unitDir.xyz } and scales hitPos = origin + dist * unitDir.
        float invLen = 1.0f / maxDist;
        NativeRayLine line = { start.x, start.y, start.z, dx * invLen, dy * invLen, dz * invLen };
        NativeRayHit hit = {};
        float dist = maxDist;
        using RayCastFn = NativeRayHit* (__thiscall*)(void*, NativeRayHit*, void*, const NativeRayLine*, float*, bool);
        ((RayCastFn)(core + 0x167a0))(authority, &hit, nullptr, &line, &dist, true);
        ++totalRayCasts;
        if (dist < maxDist - 0.01f && dist >= 0.0f) {
            Vec3 p = { hit.hitPos[0], hit.hitPos[1], hit.hitPos[2] };
            if (!validVec3(p) || (p.x == 0.0f && p.y == 0.0f && p.z == 0.0f)) {
                p = { start.x + line.ex * dist, start.y + line.ey * dist, start.z + line.ez * dist };
            }
            if (validVec3(p)) {
                outHit = p;
                outDist = dist;
                return true;
            }
        }
        return false;
    }

    bool hasLineOfSight(const Vec3& fromEye, const Vec3& toChest) {
        Vec3 hit = {};
        float hitDist = 0.0f;
        float targetDist = dist3(fromEye, toChest);
        if (targetDist < 0.35f) return true;
        if (!rayCastMap(fromEye, toChest, hit, hitDist)) return true;
        return hitDist >= targetDist - 0.35f;
    }

    bool probeGroundDepth(float x, float refY, float z, float maxDepth, float& outGroundY) {
        Vec3 top = { x, refY + 0.95f, z };
        Vec3 bot = { x, refY - maxDepth, z };
        Vec3 hit = {};
        float d = 0.0f;
        if (!rayCastMap(top, bot, hit, d)) return false;
        outGroundY = hit.y;
        return true;
    }

    bool probeGround(float x, float refY, float z, float& outGroundY) {
        return probeGroundDepth(x, refY, z, 5.0f, outGroundY);
    }

    bool hasGroundAtBand(float x, float minY, float maxY, float z) {
        // Probe down 45m below minY so multi-deck palaces (e.g. Pisces upper
        // elevator ring y=69.5 above lower basin y=20.0) count as continuous
        // palace structure, while bottomless sky voids between islands still miss.
        Vec3 top = { x, maxY + 14.0f, z };
        Vec3 bot = { x, minY - 45.0f, z };
        Vec3 hit = {};
        float d = 0.0f;
        if (!rayCastMap(top, bot, hit, d)) return false;
        return hit.y >= minY - 44.5f && hit.y <= maxY + 13.5f;
    }

    // Distinguishes continuous solid palace/bridge geometry (e.g. Capricorn 146m bridge)
    // from bottomless floating-island voids (e.g. Leo<->Virgo 49m, Sagittarius 19m chasms,
    // Aquarius<->Capricorn 92m) without hardcoding any map names or coordinates.
    bool hasWalkableGroundSpan(const Vec3& a, const Vec3& b, float maxXZ,
                               float maxClimbUp = 18.5f, float maxDropDown = 42.0f) {
        if (!portalWalkReachable(a, b, maxXZ, maxClimbUp, maxDropDown)) return false;
        const float dx = b.x - a.x;
        const float dz = b.z - a.z;
        const float horiz = sqrtf(dx * dx + dz * dz);
        if (horiz <= 3.5f) return true;
        const float minY = (a.y < b.y ? a.y : b.y) - 4.0f;
        const float maxY = (a.y > b.y ? a.y : b.y) + 4.0f;
        const float perpX = -dz / horiz;
        const float perpZ = dx / horiz;
        const bool wideProbe = horiz > 24.0f;
        auto sampleSupported = [&](float px, float pz) -> bool {
            if (hasGroundAtBand(px, minY, maxY, pz)) return true;
            if (hasGroundAtBand(px + perpX * 4.5f, minY, maxY, pz + perpZ * 4.5f)) return true;
            if (hasGroundAtBand(px - perpX * 4.5f, minY, maxY, pz - perpZ * 4.5f)) return true;
            if (wideProbe) {
                if (hasGroundAtBand(px + perpX * 8.5f, minY, maxY, pz + perpZ * 8.5f)) return true;
                if (hasGroundAtBand(px - perpX * 8.5f, minY, maxY, pz - perpZ * 8.5f)) return true;
            }
            return false;
        };
        // Fast reject across inter-island voids at the midpoint first.
        if (!sampleSupported(a.x + dx * 0.5f, a.z + dz * 0.5f)) return false;
        int steps = (int)(horiz / 5.5f);
        if (steps < 2) steps = 2;
        if (steps > 24) steps = 24;
        for (int k = 1; k < steps; ++k) {
            const float t = (float)k / (float)steps;
            if (fabsf(t - 0.5f) < 0.03f) continue;
            if (!sampleSupported(a.x + dx * t, a.z + dz * t)) return false;
        }
        return true;
    }

    void rebuildPortalWalkMatrix(uint32_t newHash) {
        portalGraphHash = newHash;
        const size_t n = portals.size() < 64u ? portals.size() : 64u;
        portalWalkMatrixCount = n;
        for (size_t u = 0; u < n; ++u) {
            for (size_t v = 0; v < n; ++v) {
                portalWalkMatrix[u][v] = (u != v) &&
                    hasWalkableGroundSpan(portals[u].dest, portals[v].source, 68.0f, 18.5f, 22.0f);
            }
        }
    }

    bool placeNearHuman(BotState& b, Vec3& position, DWORD occupancyMask = 0xFFFFu) {
        Vec3 anchor = {};
        float nearest = 1e9f;
        int anchorSeat = -1;
        for (int seat = 0; seat < 4; ++seat) if (plan.humanMask & (1u << seat)) {
            BYTE* human = *(BYTE**)(authority + 28 + seat * 4);
            int hp = 0;
            if (!readPlayerAlive(human, hp)) continue;
            Vec3 p = readPlayerPos(human);
            float d = dist3(position, p);
            if (validVec3(p) && d < nearest) { anchor = p; nearest = d; anchorSeat = seat; }
        }
        bool towerAnchor = false;
        if (anchorSeat < 0) {
            // All humans dead during bot respawn: anchor safely near nearest living PVE tower.
            if (pveTowers.empty()) collectPveTowers();
            for (const auto& t : pveTowers) {
                if (t.hp <= 0 || !validVec3(t.pos)) continue;
                const float d = dist3(position, t.pos);
                if (d < nearest) { anchor = t.pos; nearest = d; towerAnchor = true; }
            }
            if (!towerAnchor) return false;
        }
        // The retail round starts with the human origin above the floor and
        // lets native gravity settle it. Search relative to that same floor so
        // nearby lower steps are not mistaken for another storey.
        float anchorGround = anchor.y;
        if (probeGround(anchor.x, anchor.y, anchor.z, anchorGround) &&
            anchor.y >= anchorGround && anchor.y - anchorGround <= 2.0f) anchor.y = anchorGround;

        int usedTier = -1;
        static constexpr float kTierSep[3] = { kSpawnBodySeparation, 1.35f, 1.00f };
        static constexpr float kTierMaxDy[3] = { 1.10f, 2.60f, 3.80f };
        static constexpr float kTierFootprint[3] = { 0.55f, 0.40f, 0.30f };
        static constexpr float kTierEdgeMaxDy[3] = { 0.45f, 0.65f, 0.85f };
        static constexpr float kTierHeadroom[3] = { 1.80f, 1.70f, 1.65f };

        bool placed = findTeammateSpawnTiered(anchor, b.seat, position, [&](Vec3& p, int tier) {
            const float maxDy = kTierMaxDy[tier];
            const float footprint = kTierFootprint[tier];
            const float edgeMaxDy = kTierEdgeMaxDy[tier];
            const float headroom = kTierHeadroom[tier];
            const float minSep = kTierSep[tier];
            float ground = anchor.y;
            if (!probeGroundDepth(p.x, anchor.y + (tier > 0 ? 1.5f : 0.0f), p.z, maxDy + 1.5f, ground) ||
                fabsf(ground - anchor.y) > maxDy) return false;
            p.y = ground;
            // Stay on the same side of walls / continuous floor as the anchor.
            if (tier == 0) {
                if (!hasLineOfSight({anchor.x, anchor.y + 0.85f, anchor.z}, {p.x, p.y + 0.85f, p.z})) return false;
            } else if (tier == 1) {
                if (!hasLineOfSight({anchor.x, anchor.y + 0.95f, anchor.z}, {p.x, p.y + 0.95f, p.z}) &&
                    !hasWalkableGroundSpan(anchor, p, 14.0f, 3.0f, 3.0f)) return false;
            } else {
                if (!hasWalkableGroundSpan(anchor, p, 18.0f, 4.2f, 4.2f)) return false;
            }
            Vec3 hit = {}; float distance = 0.0f;
            if (rayCastMap({p.x, p.y + 0.10f, p.z}, {p.x, p.y + headroom, p.z}, hit, distance)) return false;
            const float offsets[4][2] = {{footprint,0}, {-footprint,0}, {0,footprint}, {0,-footprint}};
            for (const auto& offset : offsets) {
                float edgeGround = p.y;
                if (!probeGround(p.x + offset[0], p.y, p.z + offset[1], edgeGround) ||
                    fabsf(edgeGround - p.y) > edgeMaxDy) return false;
                const float clearLow = (tier == 0) ? 0.25f : 0.40f;
                for (float height : {clearLow, 1.20f}) {
                    if (rayCastMap({p.x, p.y + height, p.z}, {p.x + offset[0], p.y + height, p.z + offset[1]}, hit, distance)) return false;
                }
            }
            for (int seat = 0; seat < kMaxMatchPlayers; ++seat) {
                if (seat == b.seat || !(plan.fullMask & occupancyMask & (1u << seat))) continue;
                BYTE* other = *(BYTE**)(authority + 28 + seat * 4);
                int hp = 0;
                if (!readPlayerAlive(other, hp)) continue;
                Vec3 otherPos = (bots[seat].active && bots[seat].hasSyncedPos) ? bots[seat].pos : readPlayerPos(other);
                if (validVec3(otherPos) && spawnBodiesOverlapWithSeparation(p, otherPos, minSep)) return false;
            }
            return true;
        }, &usedTier);
        const float usedSep = (usedTier >= 0 && usedTier < 3) ? kTierSep[usedTier] : kSpawnBodySeparation;
        if (log) {
            if (towerAnchor) {
                fprintf(log, "PVE teammate tower-spawn seat=%d placed=%d pos=%.3f,%.3f,%.3f anchor=%.3f,%.3f,%.3f separation=%.2f tier=%d\n",
                        b.seat, placed ? 1 : 0, position.x, position.y, position.z,
                        anchor.x, anchor.y, anchor.z, usedSep, usedTier);
            } else {
                fprintf(log, "PVE teammate spawn seat=%d human=%d placed=%d pos=%.3f,%.3f,%.3f anchor=%.3f,%.3f,%.3f separation=%.2f tier=%d\n",
                        b.seat, anchorSeat, placed ? 1 : 0, position.x, position.y, position.z,
                        anchor.x, anchor.y, anchor.z, usedSep, usedTier);
            }
            fflush(log);
        }
        return placed;
    }

    bool pvpSpawnBodyClear(const Vec3& position, int ownSeat, DWORD occupancyMask = 0xFFFFu) {
        // Reserve the landing footprint too: Coin has native airborne spawns.
        auto footprint = [&](Vec3 p) {
            float ground = p.y;
            if (mode == 4 && probeGroundDepth(p.x, p.y, p.z, 12.0f, ground) &&
                ground <= p.y && p.y - ground <= 10.0f) p.y = ground;
            return p;
        };
        const Vec3 p = footprint(position);
        for (int seat = 0; seat < kMaxMatchPlayers; ++seat) {
            if (seat == ownSeat || !(plan.fullMask & occupancyMask & (1u << seat))) continue;
            BYTE* other = *(BYTE**)(authority + 28 + seat * 4);
            int hp = 0;
            if (!readPlayerAlive(other, hp)) continue;
            Vec3 op = (bots[seat].active && bots[seat].hasSyncedPos)
                ? bots[seat].pos : readPlayerPos(other);
            if (validVec3(op) && spawnBodiesOverlap(p, footprint(op))) return false;
            if (visibleGm && (plan.humanMask & (1u << seat))) {
                // The local human's retail input owns its display spawn; the
                // authority follows that position on the first input packet.
                Vec3 vp = readPlayerPos(*(BYTE**)(visibleGm + 28 + seat * 4));
                if (validVec3(vp) && spawnBodiesOverlap(p, footprint(vp))) return false;
            }
        }
        return true;
    }

    bool pvpSpawnGeometryClear(const Vec3& p) {
        if (!validVec3(p)) return false;
        float ground = p.y;
        if (!probeGroundDepth(p.x, p.y, p.z, 12.0f, ground) ||
            ground > p.y + 0.10f || p.y - ground > 10.0f) return false;
        Vec3 hit = {}; float distance = 0.0f;
        if (rayCastMap({p.x, ground + 0.10f, p.z}, {p.x, ground + 1.80f, p.z}, hit, distance)) return false;
        const float offsets[4][2] = {{0.40f,0}, {-0.40f,0}, {0,0.40f}, {0,-0.40f}};
        for (const auto& offset : offsets) {
            float edge = ground;
            if (!probeGround(p.x + offset[0], ground, p.z + offset[1], edge) ||
                fabsf(edge - ground) > 0.65f) return false;
            for (float height : {0.40f, 1.20f})
                if (rayCastMap({p.x, ground + height, p.z},
                    {p.x + offset[0], ground + height, p.z + offset[1]}, hit, distance)) return false;
        }
        return true;
    }

    bool placePvpSpawn(BotState& b, Vec3& position, DWORD occupancyMask = 0xFFFFu) {
        const bool valid = validVec3(position) &&
            position.x * position.x + position.y * position.y + position.z * position.z >= 0.01f;
        // Preserve safe native airborne starts; reject unsupported or obstructed
        // points even when no other actor overlaps them.
        if (valid && pvpSpawnGeometryClear(position) && pvpSpawnBodyClear(position, b.seat, occupancyMask)) return true;
        auto validate = [&](Vec3& p) {
            float ground = p.y;
            if (!validVec3(p) || !probeGroundDepth(p.x, p.y, p.z, 12.0f, ground) ||
                fabsf(ground - p.y) > 10.0f) return false;
            p.y = ground;
            if (!pvpSpawnBodyClear(p, b.seat, occupancyMask)) return false;
            Vec3 hit = {}; float distance = 0.0f;
            if (rayCastMap({p.x, p.y + 0.10f, p.z}, {p.x, p.y + 1.80f, p.z}, hit, distance)) return false;
            const float offsets[4][2] = {{0.40f,0}, {-0.40f,0}, {0,0.40f}, {0,-0.40f}};
            for (const auto& offset : offsets) {
                float edge = p.y;
                if (!probeGround(p.x + offset[0], p.y, p.z + offset[1], edge) ||
                    fabsf(edge - p.y) > 0.65f) return false;
                for (float height : {0.40f, 1.20f})
                    if (rayCastMap({p.x, p.y + height, p.z},
                        {p.x + offset[0], p.y + height, p.z + offset[1]}, hit, distance)) return false;
            }
            return true;
        };
        bool placed = false;
        for (size_t wi = 0; wi < waypoints.size(); ++wi) {
            Vec3 candidate = waypoints[((size_t)b.seat + wi) % waypoints.size()];
            if (validate(candidate)) { position = candidate; placed = true; break; }
        }
        if (!placed && (valid || !waypoints.empty())) {
            const Vec3 anchor = valid ? position : waypoints.front();
            placed = findTeammateSpawnTiered(anchor, b.seat, position,
                [&](Vec3& p, int) { return validate(p); });
        }
        if (log) {
            fprintf(log, "PVP safe-spawn seat=%d placed=%d pos=%.3f,%.3f,%.3f separation=%.2f\n",
                    b.seat, placed ? 1 : 0, position.x, position.y, position.z, kSpawnBodySeparation);
            fflush(log);
        }
        return placed;
    }

    void addWaypointUnique(std::vector<Vec3>& list, const Vec3& p) {
        if (!validVec3(p)) return;
        if (p.x * p.x + p.y * p.y + p.z * p.z < 0.01f) return;
        for (const auto& existing : list) {
            if (dist3(existing, p) < 2.0f) return;
        }
        if (list.size() < 128) list.push_back(p);
    }

    void harvestSpawnArray(DWORD ptrOffset, DWORD countOffset, bool isItemArray) {
        BYTE** nodes = *(BYTE***)(authority + ptrOffset);
        DWORD count = *(DWORD*)(authority + countOffset);
        if (!nodes || count == 0 || count > 64) return;
        for (DWORD i = 0; i < count; ++i) {
            if (!nodes[i]) continue;
            Vec3 p = readNodeWorldPos(nodes[i]);
            addWaypointUnique(waypoints, p);
            if (isItemArray) addWaypointUnique(itemWaypoints, p);
        }
    }

    void sendMoveSync(BotState& b, BYTE* authPlayer, BYTE animState, bool snapPos) {
        int nowMs = (int)(*(float*)(authority + 396) * 1000.0f);
        MoveSyncPayload payload = packMoveSyncPayload(
            b.pos.x, b.pos.y, b.pos.z,
            b.vel.x, b.vel.y, b.vel.z,
            b.pitchDeg, b.yawDeg, b.airborne);

        // Keep authority node synchronized immediately for accurate hitboxes & bullets.
        ((int (__thiscall*)(void*, void*, int))(core + 0x264e0))(authPlayer, payload.pos, 0);
        *(float*)(authPlayer + 0x124) = b.pitchDeg;
        *(float*)(authPlayer + 0x128) = b.yawDeg;
        *(float*)(authPlayer + 0x12c) = 0.0f;

        alignas(4) BYTE command[160] = {};
        ((void* (__thiscall*)(void*))(core + 0xb53b0))(command);
        *(int*)(command + 12) = nowMs;
        command[16] = (BYTE)b.seat;
        command[17] = animState;
        command[18] = 0;
        command[19] = snapPos ? 1 : 0;
        memcpy(command + 20, payload.pos, 12);
        memcpy(command + 32, payload.charRot, 12);
        memcpy(command + 44, payload.unitVel, 12);
        memcpy(command + 56, payload.unitAccel, 12);
        memcpy(command + 68, payload.camRot, 12);
        // CGameSystem::OnMove (RVA 0xC8062..0xC8082) decodes +80/+81 as
        // unsigned bytes / 255 seconds, then CPlayerMovement (0x2E23C) sets
        // CPlayerUnit+0x234/+0x238. A zero duration freezes remote units between
        // 30 Hz packets; +84 is a vector component, not a duration.
        // 12/255 = 47 ms covers the 33..42 ms authority cadence.
        const float velSq = b.vel.x * b.vel.x + b.vel.y * b.vel.y + b.vel.z * b.vel.z;
        command[80] = (velSq > 0.01f) ? 12 : 0;
        command[81] = 0;
        *(float*)(command + 84) = 0.0f;
        *(float*)(command + 88) = 0.0f;
        *(float*)(command + 92) = 0.0f;

        ((void (__thiscall*)(void*, void*, int, int))(core + 0xb6e10))(logic, command, 0, 0);
        if (snapPos) {
            // B6E10 suppresses B67B0 in local logic state 2 and clears the
            // outgoing snap flag. Publish the native S2C spawn snapshot as
            // well, so the ready screen and LAN peers use the same position.
            *(BYTE**)command = core + 0x146524; // Msg_S2C_PlayerMove
            *(WORD*)(command + 4) = 2101;
            ((int (__thiscall*)(void*, void*))(core + 0xb67b0))(logic, command);
            BYTE* shown = visibleGm ? *(BYTE**)(visibleGm + 28 + b.seat * 4) : nullptr;
            if (shown) applyVisiblePlayerSnap(core, visibleGm, shown, payload.pos, b.pitchDeg, b.yawDeg);
        }
        ++b.movesSent;
    }

    void syncHumanSpawn(int seat, bool initial) {
        BYTE* player = *(BYTE**)(authority + 28 + seat * 4);
        BYTE* shown = visibleGm ? *(BYTE**)(visibleGm + 28 + seat * 4) : nullptr;
        BotState spawn = {};
        spawn.seat = seat;
        // Reserve human spawns first; AI are placed around them afterwards.
        // A native revival instead checks every currently living actor.
        spawn.pos = readPlayerPos(initial && shown ? shown : player);
        spawn.pitchDeg = *(float*)(player + 0x124);
        spawn.yawDeg = *(float*)(player + 0x128);
        const Vec3 before = spawn.pos;
        const DWORD occupied = initial ? (plan.humanMask & ((1u << seat) - 1u)) : plan.fullMask;
        if (mode != 6) {
            placePvpSpawn(spawn, spawn.pos, occupied);
        } else if (!pvpSpawnBodyClear(spawn.pos, seat, occupied)) {
            placeNearHuman(spawn, spawn.pos, occupied);
        }
        // Align the host's own visible manager before snapping if it lagged a
        // frame behind authority CheckRespawn, so its local timer cannot undo
        // this spawn on the next frame.
        if (!initial && visibleGm) alignVisibleRespawnIfDead(core, visibleGm, seat, false);
        // Both local inputs and remote displays must start at this one native
        // snapshot, rather than retaining each peer's independent random draw.
        sendMoveSync(spawn, player, 0x24, true);
        if (onHumanSpawn) {
            HumanSpawnSnapPacket pkt = {};
            pkt.seat = (DWORD)seat;
            pkt.flags = initial ? 1u : 0u;
            pkt.pos[0] = spawn.pos.x;
            pkt.pos[1] = spawn.pos.y;
            pkt.pos[2] = spawn.pos.z;
            pkt.pitchDeg = spawn.pitchDeg;
            pkt.yawDeg = spawn.yawDeg;
            onHumanSpawn(pkt);
        }
        if (log) {
            fprintf(log, "Human safe-spawn seat=%d initial=%d moved=%d pos=%.3f,%.3f,%.3f\n",
                seat, initial ? 1 : 0, dist3(before, spawn.pos) > 0.01f ? 1 : 0,
                spawn.pos.x, spawn.pos.y, spawn.pos.z);
            fflush(log);
        }
    }

    void sendFireAction(BotState& b, const float origin[3], const float angles[3]) {
        int nowMs = (int)(*(float*)(authority + 396) * 1000.0f);
        alignas(4) BYTE command[160] = {};
        ((void* (__thiscall*)(void*))(core + 0xb5470))(command);
        *(BYTE**)command = core + 0x14653c;
        *(WORD*)(command + 4) = 2104;
        *(int*)(command + 12) = nowMs;
        command[16] = (BYTE)b.seat;
        command[24] = 0; // Primary fire
        memcpy(command + 52, origin, 12);
        memcpy(command + 64, angles, 12);
        ((void (__thiscall*)(void*, void*, int, int))(core + 0xb70f0))(logic, command, 0, 0);
        ++b.shotsFired;
    }

    void sendReloadAction(BotState& b) {
        int nowMs = (int)(*(float*)(authority + 396) * 1000.0f);
        alignas(4) BYTE command[160] = {};
        ((void* (__thiscall*)(void*))(core + 0xb5470))(command);
        *(BYTE**)command = core + 0x14653c;
        *(WORD*)(command + 4) = 2104;
        *(int*)(command + 12) = nowMs;
        command[16] = (BYTE)b.seat;
        command[24] = 7; // Reload
        ((void (__thiscall*)(void*, void*, int, int))(core + 0xb70f0))(logic, command, 0, 0);
        ++b.reloadsSent;
    }

    void sendSwitchWeaponAction(BotState& b, BYTE slot) {
        int nowMs = (int)(*(float*)(authority + 396) * 1000.0f);
        alignas(4) BYTE command[160] = {};
        ((void* (__thiscall*)(void*))(core + 0xb5470))(command);
        *(BYTE**)command = core + 0x14653c;
        *(WORD*)(command + 4) = 2104;
        *(int*)(command + 12) = nowMs;
        command[16] = (BYTE)b.seat;
        command[24] = 9; // Switch weapon slot
        command[88] = slot; // Verified at patrix_md.dll 0x100B72A8 (esi + 0x58)
        ((void (__thiscall*)(void*, void*, int, int))(core + 0xb70f0))(logic, command, 0, 0);
    }

    // Verified from patrix_md.dll 0xE3C73 & 0xB718F/0xB72E3:
    // Msg 2104 action 0x0F enters CGameManager::StartTeleport (0x18570), which
    // validates distSq < 3.0f to an enabled patrix_teleport and completes natively after 0.5s.
    void sendTeleportAction(BotState& b) {
        int nowMs = (int)(*(float*)(authority + 396) * 1000.0f);
        alignas(4) BYTE command[160] = {};
        ((void* (__thiscall*)(void*))(core + 0xb5470))(command);
        *(BYTE**)command = core + 0x14653c;
        *(WORD*)(command + 4) = 2104;
        *(int*)(command + 12) = nowMs;
        command[16] = (BYTE)b.seat;
        command[24] = 0x0F;
        ((void (__thiscall*)(void*, void*, int, int))(core + 0xb70f0))(logic, command, 0, 0);
        ++b.teleportsSent;
    }

    // Retail F producer 0xE38D0: Msg2104 action 24, kind at +0x82,
    // camera rotation at +0x40. 0xB744D applies it and replicates Msg2201.
    void updateHeldItem(BotState& b, BYTE* player, BYTE* unit, float dt) {
        if (mode == 6 || (mode != 4 && itemMode == 0) || unit[0x174] == 0) {
            b.itemRollActive = false;
            return;
        }
        if (!b.itemRollActive) {
            memset(b.itemRoulette, 0, sizeof(b.itemRoulette));
            ((void (__thiscall*)(void*))(core + 0x4C7F0))(b.itemRoulette);
            b.itemRollActive = true;
            b.itemRollStopped = false;
            b.itemRollTime = 0.0f;
            b.itemUseCooldown = 0.0f;
        }
        b.itemRollTime += dt;
        b.itemUseCooldown -= dt;
        ((int (__thiscall*)(void*, float))(core + 0x4C970))(b.itemRoulette, dt);
        if (!b.itemRollStopped && b.itemRollTime >= 0.35f + (float)(b.seat % 6) * 0.22f) {
            ((void (__thiscall*)(void*))(core + 0x4CB70))(b.itemRoulette);
            b.itemRollStopped = true;
        }
        int kind = *(int*)(b.itemRoulette + 0x110);
        if (!b.itemRoulette[0x114] || kind < 0 || kind > 5 || b.itemUseCooldown > 0.0f) return;
        // Native availability: 7=can use; 9=busy/dead; 12=no item.
        if (((int (__thiscall*)(void*))(core + 0x20A90))(player) != 7 ||
            ((bool (__thiscall*)(void*, int))(core + 0x20BD0))(player, 0) ||
            ((bool (__thiscall*)(void*, int))(core + 0x20BD0))(player, 1)) return;
        if (kind == 2 && *(int*)(player + 0x194) <= 0) {
            // Native first F press gives the charm three shots (0xEEDD4).
            *(int*)(player + 0x194) = 3;
        }
        alignas(4) BYTE command[160] = {};
        ((void* (__thiscall*)(void*))(core + 0xB5470))(command);
        *(BYTE**)command = core + 0x14653C;
        *(WORD*)(command + 4) = 2104;
        *(int*)(command + 12) = (int)(*(float*)(authority + 396) * 1000.0f);
        command[16] = (BYTE)b.seat;
        command[24] = 24;
        command[0x82] = (BYTE)kind;
        const float angles[3] = { b.pitchDeg, b.yawDeg, 0.0f };
        memcpy(command + 0x40, angles, sizeof(angles));
        ((void (__thiscall*)(void*, void*, int, int))(core + 0xB70F0))(logic, command, 0, 0);
        // Retail action24 applies locally but does not call B68A0. Queue its
        // matching Msg2105 at the same queue-only site (B6936), so the native
        // 2201 relay reaches guests without applying the host effect twice.
        *(BYTE**)command = core + 0x146554;
        *(WORD*)(command + 4) = 2105;
        ((void (__thiscall*)(void*, void*))(core + 0xB66F0))(logic + 0xA4, command);
        // Remote actors clear this flag after each charm shot. Keep it for
        // an AI input owner until the original native three charges run out.
        if (kind == 2 && *(int*)(player + 0x194) > 0) {
            ((void (__thiscall*)(void*, int))(core + 0x2F020))(unit, 1);
        }
        b.itemUseCooldown = 0.85f;
        if (log) {
            fprintf(log, "Bot F item seat=%d kind=%d held=%u charges=%d rollSec=%.3f\n",
                    b.seat, kind, (unsigned)unit[0x174], *(int*)(player + 0x194), b.itemRollTime);
            fflush(log);
        }
    }

    // Scan live map pickups/coins from verified CGameManager+0x138 (array) / +0x140 (count).
    // Walking over an active pickup is handled natively by retail authority (0x10018B8C).
    bool findNearestLivePickup(const Vec3& fromPos, float maxDist, Vec3& outPos) const {
        if (!authority || maxDist <= 0.0f) return false;
        BYTE** items = *(BYTE***)(authority + 0x138);
        DWORD count = *(DWORD*)(authority + 0x140);
        if (!items || (uintptr_t)items < 0x10000u || count == 0 || count > 256u) return false;
        float bestDist = maxDist;
        bool found = false;
        for (DWORD i = 0; i < count; ++i) {
            BYTE* node = items[i];
            if (!node || (uintptr_t)node < 0x10000u) continue;
            void** vt = *(void***)node;
            if (!vt || (uintptr_t)vt < 0x10000u) continue;
            Vec3 pos = {};
            ((Vec3* (__thiscall*)(void*, Vec3*))vt[116 / 4])(node, &pos);
            if (!validVec3(pos)) continue;
            if (fabsf(pos.y - fromPos.y) > 4.5f) continue;
            float d = distXZ(fromPos, pos);
            if (d >= 0.8f && d < bestDist) {
                bestDist = d;
                outPos = pos;
                found = true;
            }
        }
        return found;
    }

    bool hasReachablePveAmmoPickup(const Vec3& pos) {
        if (pvePickups.empty() || !validVec3(pos)) return false;
        for (const auto& item : pvePickups) {
            if (!isPveAmmoPickupKind(item.kind)) continue;
            if (hasWalkableGroundSpan(pos, item.pos, 55.0f, 12.0f, 16.0f)) return true;
        }
        return false;
    }

    void pickNextPatrolGoal(BotState& b, bool wantAmmo = false, bool wantHealth = false) {
        if (mode == 6) {
            b.portalActive = false;
            b.portalIndex = -1;
            b.seekingAmmo = false;
            b.seekingHealth = false;

            // 1. Native PVE supply resupply (ammo kinds 2/8/17, health kind 0) on the same island.
            if ((wantAmmo || wantHealth) && !pvePickups.empty()) {
                float bestScore = 1e9f;
                Vec3 bestPickup = {};
                bool bestIsAmmo = false;
                bool foundPickup = false;
                for (const auto& item : pvePickups) {
                    const bool isAmmo = isPveAmmoPickupKind(item.kind);
                    const bool isHealth = isPveHealthPickupKind(item.kind);
                    if (!((wantAmmo && isAmmo) || (wantHealth && isHealth))) continue;
                    if (!hasWalkableGroundSpan(b.pos, item.pos, 55.0f, 12.0f, 16.0f)) continue;
                    float score = dist3(b.pos, item.pos);
                    // Prioritize ammo slightly over health when primary is dry.
                    if (wantAmmo && isAmmo) score -= 12.0f;
                    if (score < bestScore) {
                        bestScore = score;
                        bestPickup = item.pos;
                        bestIsAmmo = isAmmo;
                        foundPickup = true;
                    }
                }
                if (foundPickup) {
                    b.moveGoal = bestPickup;
                    b.hasMoveGoal = true;
                    b.seekingAmmo = bestIsAmmo;
                    b.seekingHealth = !bestIsAmmo;
                    b.goalTimer = 2.2f;
                    return;
                }
            }

            Vec3 humans[4] = {};
            size_t humanCount = 0;
            for (int seat = 0; seat < 4; ++seat) if (plan.humanMask & (1u << seat)) {
                BYTE* human = *(BYTE**)(authority + 28 + seat * 4);
                int hp = 0;
                if (!readPlayerAlive(human, hp)) continue;
                Vec3 pos = readPlayerPos(human);
                if (validVec3(pos)) humans[humanCount++] = pos;
            }
            std::vector<Vec3> npcPos;
            npcPos.reserve(npcTargets.size());
            for (const auto& npc : npcTargets) npcPos.push_back(npc.position);

            auto sameIsland = [&](const Vec3& a, const Vec3& c) {
                return hasWalkableGroundSpan(a, c, 165.0f, 18.5f, 42.0f);
            };
            Vec3 objective = {};
            bool combatAdvance = false;
            bool found = selectPveObjectiveGoalEx(
                b.pos, b.seat, humans, humanCount,
                npcPos.data(), npcPos.size(),
                pveTowers.data(), pveTowers.size(),
                sameIsland, objective, combatAdvance);

            if (found && b.teleportCooldown <= 0.0f && !portals.empty()) {
                const int blockedIdx = (b.blockedPortalTimer > 0.0f) ? b.blockedPortalIndex : -1;
                const Vec3* avoidReturn = (b.recentReturnTimer > 0.0f && validVec3(b.recentReturnDest))
                    ? &b.recentReturnDest : nullptr;
                auto canWalkPortalLeg = [&](const Vec3& a, const Vec3& c, bool isToGoal) {
                    return hasWalkableGroundSpan(a, c, 165.0f, 18.5f, isToGoal ? 42.0f : 22.0f);
                };
                auto canLinkPortal = [&](size_t u, size_t v) {
                    return (u < portalWalkMatrixCount && v < portalWalkMatrixCount) ? portalWalkMatrix[u][v] : false;
                };
                int portalIdx = choosePortalForGoalGraph(
                    b.pos, objective, portals.data(), portals.size(),
                    canWalkPortalLeg, canLinkPortal, 65.0f, blockedIdx, avoidReturn);
                if (portalIdx >= 0 && (size_t)portalIdx < portals.size()) {
                    b.portalActive = true;
                    b.portalIndex = portalIdx;
                    b.portalSource = portals[portalIdx].source;
                    b.portalDest = portals[portalIdx].dest;
                    b.portalStallTimer = 0.0f;
                    b.moveGoal = portals[portalIdx].source;
                    b.hasMoveGoal = true;
                    b.goalTimer = 2.2f;
                    return;
                }
            }

            Vec3 anchor = found ? objective : b.pos;
            Vec3 candidate = anchor;
            if (found && !combatAdvance) {
                float angle = (float)b.seat * 2.39996323f;
                float radius = 2.5f + 0.45f * (float)(b.seat / 6);
                candidate = { anchor.x + sinf(angle) * radius, anchor.y, anchor.z + cosf(angle) * radius };
                // Some native spawn slots already sit inside their first formation point.
                // Rotate to a second ring so the teammate does not repeatedly conclude
                // that it has reached the same goal and remain stationary.
                if (distXZ(b.pos, candidate) < 2.2f) {
                    float alternate = angle + 1.5707963f;
                    float alternateRadius = radius + 1.8f;
                    Vec3 second = { anchor.x + sinf(alternate) * alternateRadius, anchor.y, anchor.z + cosf(alternate) * alternateRadius };
                    if (distXZ(b.pos, second) > 2.2f) candidate = second;
                }
                float candGround = anchor.y;
                if (!probeGround(candidate.x, anchor.y, candidate.z, candGround)) candidate = anchor;
            } else if (found && combatAdvance) {
                float angle = (float)b.seat * 2.39996323f;
                float radius = 2.2f + 0.35f * (float)(b.seat % 4);
                candidate = { anchor.x + sinf(angle) * radius, anchor.y, anchor.z + cosf(angle) * radius };
                float candGround = anchor.y;
                if (!probeGround(candidate.x, anchor.y, candidate.z, candGround)) candidate = anchor;
            }
            b.moveGoal = candidate;
            b.hasMoveGoal = found;
            b.goalTimer = 0.65f;
            return;
        }
        // 1. Live map pickup seeking: actively grab dropped/spawned coins in Coin Mode (mode 4)
        //    and spawned item crates in Item Mode (itemMode != 0) from CGameManager+0x138/+0x140.
        if ((mode == 4 || itemMode != 0)) {
            Vec3 pickupPos = {};
            float seekRadius = (mode == 4) ? 42.0f : 32.0f;
            float seekChance = (mode == 4) ? 0.72f : 0.60f;
            if (b.rng.nextFloat01() < seekChance && findNearestLivePickup(b.pos, seekRadius, pickupPos)) {
                b.moveGoal = pickupPos;
                b.hasMoveGoal = true;
                b.goalTimer = 3.5f + b.rng.nextFloat01() * 2.0f;
                return;
            }
        }
        // 2. Fallback to static item spawn anchors in Item Mode when no live crate is nearby yet.
        if (itemMode && !itemWaypoints.empty() && b.rng.nextFloat01() < 0.35f) {
            size_t idx = b.rng.nextU32() % itemWaypoints.size();
            b.moveGoal = itemWaypoints[idx];
            b.hasMoveGoal = true;
            b.goalTimer = 4.0f + b.rng.nextFloat01() * 2.5f;
            return;
        }
        // 3. Actively push toward a live enemy's neighborhood (70% in team modes 0/5 so opposing
        //    spawns converge quickly in round-based Mode 5 and TDM; 55% in Coin Mode FFA).
        const float enemyPushChance = (mode == 4) ? 0.55f : 0.70f;
        if (b.rng.nextFloat01() < enemyPushChance) {
            float bestDist = 1e9f;
            Vec3 chosen = {};
            bool found = false;
            for (int s = 0; s < kMaxMatchPlayers; ++s) {
                if (s == b.seat || !(plan.fullMask & (1u << s))) continue;
                BYTE* other = *(BYTE**)(authority + 28 + s * 4);
                int hp = 0;
                if (!readPlayerAlive(other, hp)) continue;
                int otherTeam = *(int*)(other + 68);
                if (mode != 4 && otherTeam == b.team) continue;
                Vec3 op = readPlayerPos(other);
                if (!validVec3(op)) continue;
                float d = distXZ(b.pos, op);
                if (d > 3.0f && d < bestDist) {
                    bestDist = d;
                    chosen = op;
                    found = true;
                }
            }
            if (found) {
                b.moveGoal = chosen;
                b.hasMoveGoal = true;
                b.goalTimer = 3.0f + b.rng.nextFloat01() * 2.0f;
                return;
            }
        }
        if (!waypoints.empty()) {
            int bestIdx = (int)(b.rng.nextU32() % waypoints.size());
            float bestDist = -1.0f;
            for (int tries = 0; tries < 6; ++tries) {
                int cand = (int)(b.rng.nextU32() % waypoints.size());
                float d = distXZ(b.pos, waypoints[cand]);
                if (cand != b.waypointIndex && d > 8.0f && d > bestDist) {
                    bestDist = d;
                    bestIdx = cand;
                }
            }
            b.waypointIndex = bestIdx;
            b.moveGoal = waypoints[bestIdx];
            b.hasMoveGoal = true;
            b.goalTimer = 4.5f + b.rng.nextFloat01() * 3.0f;
            return;
        }
        // Fallback random offset when a map has zero harvested spawn nodes.
        float angle = b.rng.nextFloat01() * 6.283185f;
        b.moveGoal = { b.pos.x + sinf(angle) * 12.0f, b.pos.y, b.pos.z + cosf(angle) * 12.0f };
        b.hasMoveGoal = true;
        b.goalTimer = 3.0f;
    }

    // Slope-aware step check: probes ahead ground first so 45-degree staircases
    // (such as Cancer palace's 44.2 deg stairs) pass cleanly while solid walls
    // and bottomless cliff voids remain blocked.
    bool canStepDirection(const Vec3& pos, float dirX, float dirZ, float probeDist,
                          bool allowDrop = false, float dropFloorMinY = -1e9f) {
        const float stepDist = (probeDist * 0.70f < 0.95f) ? (probeDist * 0.70f) : 0.95f;
        float groundY = pos.y;
        bool grounded = probeGround(pos.x + dirX * stepDist, pos.y, pos.z + dirZ * stepDist, groundY);
        if (!grounded && allowDrop) {
            grounded = probeGroundDepth(pos.x + dirX * stepDist, pos.y, pos.z + dirZ * stepDist, 42.0f, groundY) &&
                       groundY >= dropFloorMinY;
        }
        if (!grounded) return false; // Avoid walking off ledges into bottomless void
        if (allowDrop && groundY < dropFloorMinY) return false;
        if (groundY - pos.y > 1.25f) return false; // Too steep to step up without jumping
        if (!allowDrop && pos.y - groundY > 2.40f) return false; // Avoid unintended high ledge drops

        const float rayDist = (probeDist < 1.15f) ? probeDist : 1.15f;
        const float aheadBaseY = (groundY > pos.y) ? groundY : pos.y;
        Vec3 hit = {};
        float dist = 0.0f;
        // Sloped chest ray clears 0.2m-0.85m steps, stair risers and portal plinths
        // while blocking full-height walls and pillars cleanly.
        Vec3 chest = { pos.x, pos.y + 0.90f, pos.z };
        Vec3 chestAhead = { pos.x + dirX * rayDist, aheadBaseY + 0.90f, pos.z + dirZ * rayDist };
        if (rayCastMap(chest, chestAhead, hit, dist) && dist < rayDist - 0.12f) return false;
        return true;
    }

    void updateSingleBot(BotState& b, float dt) {
        BYTE* authPlayer = *(BYTE**)(authority + 28 + b.seat * 4);
        if (!authPlayer) return;
        BYTE* unit = *(BYTE**)(authPlayer + 172);
        if (!unit) return;

        int myHp = 0;
        bool alive = readPlayerAlive(authPlayer, myHp);
        if (!alive) {
            b.wasAlive = false;
            b.itemRollActive = false;
            b.wasChannelingTeleport = false;
            b.portalActive = false;
            b.portalIndex = -1;
            b.portalStallTimer = 0.0f;
            b.seekingAmmo = false;
            b.seekingHealth = false;
            b.targetSeat = -1;
            b.vel = { 0.0f, 0.0f, 0.0f };
            return;
        }

        const bool channelingTeleport = (mode == 6 && *(BYTE*)(unit + 0xF8) != 0);
        Vec3 enginePos = readPlayerPos(authPlayer);
        bool needSnap = false;
        if (mode == 6 && b.wasChannelingTeleport && !channelingTeleport && validVec3(b.portalDest)) {
            // Retail FinishTeleport (0x18430 -> 0xB1860) broadcasts Msg 2105 and clears unit+0xF8
            // while waiting for the peer's Msg 2100 at the destination. Complete that handoff
            // only after the native 0.5s channel actually finished.
            b.wasChannelingTeleport = false;
            b.portalActive = false;
            b.portalIndex = -1;
            b.portalStallTimer = 0.0f;
            // Suppress immediately taking the reverse portal back to where we just came from.
            b.recentReturnDest = b.portalSource;
            b.recentReturnTimer = 2.8f;
            b.pos = b.portalDest;
            float groundY = b.pos.y;
            if (probeGround(b.pos.x, b.pos.y, b.pos.z, groundY) && fabsf(groundY - b.pos.y) < 3.0f) {
                b.pos.y = groundY;
            }
            // Validated landing dispersion when multiple teammates stream through one portal pad.
            bool landingCrowded = false;
            for (int seat = 0; seat < kMaxMatchPlayers; ++seat) {
                if (seat == b.seat || !(plan.fullMask & (1u << seat))) continue;
                BYTE* other = *(BYTE**)(authority + 28 + seat * 4);
                int ohp = 0;
                if (!readPlayerAlive(other, ohp)) continue;
                Vec3 op = (bots[seat].active && bots[seat].hasSyncedPos) ? bots[seat].pos : readPlayerPos(other);
                if (validVec3(op) && spawnBodiesOverlapWithSeparation(b.pos, op, 1.15f)) {
                    landingCrowded = true;
                    break;
                }
            }
            if (landingCrowded) {
                for (int sample = 0; sample < 8; ++sample) {
                    const float ang = (float)b.seat * 2.39996323f + (float)sample * (6.28318531f / 8.0f);
                    const float rad = (sample < 4) ? 1.25f : 1.75f;
                    Vec3 cand = { b.pos.x + sinf(ang) * rad, b.pos.y, b.pos.z + cosf(ang) * rad };
                    float cg = b.pos.y;
                    if (!probeGround(cand.x, b.pos.y, cand.z, cg) || fabsf(cg - b.pos.y) > 1.0f) continue;
                    cand.y = cg;
                    if (!hasLineOfSight({ b.pos.x, b.pos.y + 0.85f, b.pos.z }, { cand.x, cand.y + 0.85f, cand.z })) continue;
                    bool clear = true;
                    for (int seat = 0; seat < kMaxMatchPlayers; ++seat) {
                        if (seat == b.seat || !(plan.fullMask & (1u << seat))) continue;
                        BYTE* other = *(BYTE**)(authority + 28 + seat * 4);
                        int ohp = 0;
                        if (!readPlayerAlive(other, ohp)) continue;
                        Vec3 op = (bots[seat].active && bots[seat].hasSyncedPos) ? bots[seat].pos : readPlayerPos(other);
                        if (validVec3(op) && spawnBodiesOverlapWithSeparation(cand, op, 1.10f)) { clear = false; break; }
                    }
                    if (clear) { b.pos = cand; break; }
                }
            }
            b.vel = {};
            b.airborne = false;
            b.gliding = false;
            b.glideTimer = 0.0f;
            b.climbOutTimer = 0.0f;
            b.wallFollowTimer = 0.0f;
            b.stuckAnchor = b.pos;
            b.stuckTimer = 0.0f;
            b.stuckStreak = 0;
            b.hasMoveGoal = false;
            b.targetSeat = -1;
            b.teleportCooldown = 0.55f; // Fast multi-hop traversal (Hub / Pisces elevator)
            needSnap = true;
        } else if (!b.wasAlive || !b.hasSyncedPos || (validVec3(enginePos) && dist3(enginePos, b.pos) > 3.5f)) {
            const bool spawning = !b.wasAlive || !b.hasSyncedPos;
            if (b.wasAlive == false && b.hasSyncedPos) ++b.respawns;
            b.wasAlive = true;
            b.hasSyncedPos = true;
            if (validVec3(enginePos) && (enginePos.x * enginePos.x + enginePos.y * enginePos.y + enginePos.z * enginePos.z > 0.01f)) {
                b.pos = enginePos;
            } else if (!waypoints.empty()) {
                b.pos = waypoints[(size_t)b.seat % waypoints.size()];
            }
            if (spawning) {
                if (mode == 6) placeNearHuman(b, b.pos);
                else placePvpSpawn(b, b.pos);
            }
            float groundY = b.pos.y;
            if (probeGround(b.pos.x, b.pos.y, b.pos.z, groundY) && fabsf(groundY - b.pos.y) < 3.0f) {
                b.pos.y = groundY;
            }
            b.vel = {};
            b.airborne = false;
            b.gliding = false;
            b.glideTimer = 0.0f;
            b.climbOutTimer = 0.0f;
            b.wallFollowTimer = 0.0f;
            b.stuckAnchor = b.pos;
            b.stuckTimer = 0.0f;
            b.stuckStreak = 0;
            b.reloadWait = 0.0f;
            b.burstRemaining = 0;
            b.targetSeat = -1;
            b.hasMoveGoal = false;
            b.portalActive = false;
            b.portalIndex = -1;
            b.portalStallTimer = 0.0f;
            b.seekingAmmo = false;
            b.seekingHealth = false;
            b.wasChannelingTeleport = false;
            b.teleportCooldown = spawning ? 0.8f : 2.5f;
            if (mode != 6) {
                b.pvpRecoil = {};
                b.pvpAimOffsetY = computePvpAimHeightOffset(12.0f, b.rng.nextSigned());
            }
            needSnap = true;
            // Ensure primary weapon slot 0 is selected on spawn/respawn.
            if (*(int*)(unit + 0x12c) != 0) sendSwitchWeaponAction(b, 0);
        }

        // Keep visible client from drifting too far if a packet was coalesced.
        if (!needSnap && !channelingTeleport && visibleGm) {
            BYTE* visPlayer = *(BYTE**)(visibleGm + 28 + b.seat * 4);
            Vec3 visPos = readPlayerPos(visPlayer);
            if (validVec3(visPos) && dist3(visPos, b.pos) > 1.8f) needSnap = true;
        }

        // Inspect active & fallback weapon slots.
        auto readSlotAmmo = [&](int slot, int& outMag, int& outRes) -> bool {
            outMag = -1; outRes = -1;
            if (slot < 0 || slot >= 6) return false;
            BYTE* wep = *(BYTE**)(unit + 0x90 + slot * 4);
            if (!wep) return false;
            int* magEnc = *(int**)(wep + 924);
            int* resEnc = *(int**)(wep + 936);
            if (magEnc) outMag = ~(*magEnc);
            if (resEnc) outRes = ~(*resEnc);
            return true;
        };
        int activeSlot = *(int*)(unit + 0x12c);
        if (activeSlot < 0 || activeSlot >= 6) activeSlot = 0;
        int slot0Mag = -1, slot0Res = -1, slot1Mag = -1, slot1Res = -1;
        readSlotAmmo(0, slot0Mag, slot0Res);
        const bool hasSlot1 = readSlotAmmo(1, slot1Mag, slot1Res);
        const bool hasSlot2 = (*(BYTE**)(unit + 0x90 + 2 * 4)) != nullptr;
        const int bestCombatSlot = chooseBestCombatSlot(slot0Mag, slot0Res, hasSlot1, slot1Mag, slot1Res, hasSlot2);

        if (slot0Res >= 0) {
            if (b.lastSlot0Reserve >= 0 && slot0Res > b.lastSlot0Reserve) {
                ++b.ammoPickups;
            }
            b.lastSlot0Reserve = slot0Res;
        }

        const bool wantAmmo = (mode == 6) && (slot0Mag >= 0 && slot0Res >= 0 && slot0Res == 0 && slot0Mag < 10);
        const bool wantHealth = (mode == 6) && (myHp > 0 && myHp < 45);

        BYTE* activeWeapon = *(BYTE**)(unit + 0x90 + activeSlot * 4);
        int magAmmo = -1, reserveAmmo = -1;
        readSlotAmmo(activeSlot, magAmmo, reserveAmmo);

        if (b.reloadWait > 0.0f) b.reloadWait -= dt;
        if (b.fireCooldown > 0.0f) b.fireCooldown -= dt;
        if (b.reactionTimer > 0.0f) b.reactionTimer -= dt;
        if (b.jumpCooldown > 0.0f) b.jumpCooldown -= dt;
        if (b.avoidTimer > 0.0f) b.avoidTimer -= dt;
        if (b.wallFollowTimer > 0.0f) b.wallFollowTimer -= dt;
        if (b.glideTimer > 0.0f) b.glideTimer -= dt;
        if (b.climbOutTimer > 0.0f) b.climbOutTimer -= dt;
        if (b.grenadeCooldown > 0.0f) b.grenadeCooldown -= dt;
        if (b.teleportCooldown > 0.0f) b.teleportCooldown -= dt;
        if (b.blockedPortalTimer > 0.0f) b.blockedPortalTimer -= dt;
        if (b.recentReturnTimer > 0.0f) b.recentReturnTimer -= dt;

        // Verify actual grenade ammo consumption before crediting a throw.
        if (b.pendingGrenadeVerifyTimer > 0.0f) {
            b.pendingGrenadeVerifyTimer -= dt;
            int curGrenMag = -1, curGrenRes = -1;
            readSlotAmmo(3, curGrenMag, curGrenRes);
            if (b.pendingGrenadeAmmoBefore >= 0 && curGrenMag >= 0 && curGrenMag < b.pendingGrenadeAmmoBefore) {
                ++b.grenadesThrown;
                b.pendingGrenadeAmmoBefore = -1;
                b.pendingGrenadeVerifyTimer = 0.0f;
            } else if (b.pendingGrenadeVerifyTimer <= 0.0f) {
                if (b.pendingGrenadeAmmoBefore < 0) ++b.grenadesThrown;
                b.pendingGrenadeAmmoBefore = -1;
            }
        }

        if (b.grenadeReturnTimer > 0.0f) {
            b.grenadeReturnTimer -= dt;
            if (b.grenadeReturnTimer <= 0.0f && activeSlot == 3) {
                sendSwitchWeaponAction(b, (BYTE)bestCombatSlot);
                activeSlot = bestCombatSlot;
                readSlotAmmo(activeSlot, magAmmo, reserveAmmo);
                activeWeapon = *(BYTE**)(unit + 0x90 + activeSlot * 4);
                b.fireCooldown = 0.35f;
            }
        }

        // Before stepping over a native PVE ammo pickup, ensure primary slot 0 is
        // selected so retail 0x2BB20 refills primary ammunition even if the bot had
        // temporarily swapped to sidearm or melee.
        if (mode == 6 && b.seekingAmmo && b.hasMoveGoal) {
            if (!wantAmmo) {
                b.seekingAmmo = false;
                b.hasMoveGoal = false;
            } else if (activeSlot != 0 && distXZ(b.pos, b.moveGoal) < 4.0f && b.reloadWait <= 0.0f && b.grenadeReturnTimer <= 0.0f) {
                sendSwitchWeaponAction(b, 0);
                activeSlot = 0;
                readSlotAmmo(0, magAmmo, reserveAmmo);
                activeWeapon = *(BYTE**)(unit + 0x90);
                b.reloadWait = 0.35f;
            }
        }
        if (mode == 6 && b.seekingHealth && !wantHealth) {
            b.seekingHealth = false;
            b.hasMoveGoal = false;
        }

        // Switch back to primary slot 0 once ammo resupply restores primary ammunition.
        if (activeSlot == 1 && bestCombatSlot == 0 && b.reloadWait <= 0.0f && b.grenadeReturnTimer <= 0.0f) {
            sendSwitchWeaponAction(b, 0);
            activeSlot = 0;
            readSlotAmmo(0, magAmmo, reserveAmmo);
            activeWeapon = *(BYTE**)(unit + 0x90);
            b.reloadWait = 0.45f;
        }

        // Ammo management: reload, swap to sidearm, or commit to melee when all firearms are dry.
        if (b.reloadWait <= 0.0f && activeWeapon && activeSlot <= 1 && magAmmo == 0) {
            if (reserveAmmo > 0) {
                sendReloadAction(b);
                b.reloadWait = (mode == 6) ? 1.65f : 2.3f;
                b.burstRemaining = 0;
                b.pvpRecoil = {};
            } else if (bestCombatSlot != activeSlot && !(mode == 6 && b.seekingAmmo && b.hasMoveGoal && distXZ(b.pos, b.moveGoal) < 4.0f)) {
                sendSwitchWeaponAction(b, (BYTE)bestCombatSlot);
                activeSlot = bestCombatSlot;
                readSlotAmmo(activeSlot, magAmmo, reserveAmmo);
                activeWeapon = *(BYTE**)(unit + 0x90 + activeSlot * 4);
                b.reloadWait = 0.55f;
                b.burstRemaining = 0;
                b.pvpRecoil = {};
            }
        }

        const WeaponArchetype curArch = (activeSlot == 0) ? b.primaryArchetype : WeaponArchetype::Pistol;
        if (mode != 6) decayPvpRecoil(b.pvpRecoil, curArch, dt);
        ArchetypeTuning tune = archetypeTuning(curArch);
        if (mode != 6 && activeSlot <= 1) {
            const PvpGunplayTuning pvpTune = pvpGunplayTuning(curArch);
            tune.fireIntervalSec = pvpTune.fireIntervalSec;
            tune.burstMin = pvpTune.burstMin;
            tune.burstMax = pvpTune.burstMax;
            tune.burstPauseSec = pvpTune.burstPauseSec;
        } else if (mode == 6 && activeSlot <= 1) {
            // Cooperative PVE teammates lay down sustained covering fire against
            // 1800-6800 HP monsters (still strictly bounded by retail patrix_md.dll
            // native weapon ROF, magazine capacity, and reload timing).
            tune.fireIntervalSec = (tune.fireIntervalSec * 0.60f > 0.09f) ? (tune.fireIntervalSec * 0.60f) : 0.09f;
            if (curArch == WeaponArchetype::Shotgun || curArch == WeaponArchetype::Sniper) {
                tune.burstMin = 3;
                tune.burstMax = 5;
            } else {
                tune.burstMin = 8;
                tune.burstMax = 14;
            }
            tune.burstPauseSec = 0.10f;
        }
        if (activeSlot == 2) {
            // Actively rush into slash range when fighting with melee.
            tune.idealMinDist = 0.6f;
            tune.idealMaxDist = 1.9f;
            tune.moveSpeed = 3.65f;
        }
        const float idealDist = 0.5f * (tune.idealMinDist + tune.idealMaxDist);

        // Scan enemies for line-of-sight combat target (staggered ~6 Hz full scan;
        // existing locked target is verified every tick for crisp aiming).
        Vec3 myEye = { b.pos.x, b.pos.y + 1.35f, b.pos.z };
        int bestTarget = -1;
        Vec3 bestTargetPos = {};
        Vec3 bestTargetAim = {};
        float bestTargetDist = 0.0f;
        bool bestTargetLos = false;

        b.targetScanTimer -= dt;
        if (mode == 6) {
            // NPC ids have their own namespace; never interpret them as player seats.
            myEye.y = b.pos.y + 1.25f;
            bool fullScan = b.targetScanTimer <= 0.0f || b.targetSeat < 0;
            if (!fullScan) {
                for (const auto& npc : npcTargets) if (npc.id == b.targetSeat) {
                    float d = dist3(b.pos, npc.position);
                    if (d <= 65.0f && hasLineOfSight(myEye, npc.aim)) {
                        bestTarget = npc.id; bestTargetPos = npc.position; bestTargetAim = npc.aim; bestTargetDist = d; bestTargetLos = true;
                    }
                    break;
                }
                fullScan = bestTarget < 0;
            }
            if (fullScan) {
                b.targetScanTimer = 0.16f + b.rng.nextFloat01() * 0.08f;
                float bestScore = -1e9f;
                for (const auto& npc : npcTargets) {
                    float d = dist3(b.pos, npc.position);
                    if (d > 65.0f) continue;
                    bool los = hasLineOfSight(myEye, npc.aim);
                    // Only enter combat mode for an occluded NPC when it is close on the same
                    // walkable surface; otherwise let objective/portal routing handle travel across
                    // islands (prevents Leo<->Virgo / Aries<->Taurus / Pisces-vertical cliff lock).
                    if (!los) {
                        if (d > 14.0f || fabsf(npc.position.y - b.pos.y) > 4.5f) continue;
                        if (!hasWalkableGroundSpan(b.pos, npc.position, 18.0f, 6.0f, 8.0f)) continue;
                    }
                    float score = evaluatePveNpcScore(d, los, npc.hp, npc.id, idealDist, b.targetSeat);
                    score += computePveTowerThreatBonus(npc.position, pveTowers.data(), pveTowers.size());
                    if (score > bestScore) {
                        bestScore = score; bestTarget = npc.id; bestTargetPos = npc.position;
                        bestTargetAim = npc.aim; bestTargetDist = d; bestTargetLos = los;
                    }
                }
            }
            // Immediately break combat to grab a reachable same-island native ammo
            // crate as soon as primary ammo is completely dry (instead of staying
            // locked in combat swinging a knife at high-HP PVE monsters).
            const bool primaryDry = (slot0Mag == 0 && slot0Res == 0);
            if (primaryDry && bestTarget >= 0 && bestTargetDist > 3.2f &&
                (b.seekingAmmo || hasReachablePveAmmoPickup(b.pos))) {
                bestTarget = -1;
                bestTargetLos = false;
                if (!b.seekingAmmo) b.hasMoveGoal = false;
            }
        } else {
        myEye.y = b.pos.y + 1.20f;
        const float maxPvpDist = pvpGunplayTuning(curArch).engageRangeMaxM;
        bool doFullScan = (b.targetScanTimer <= 0.0f || b.targetSeat < 0);
        if (!doFullScan && b.targetSeat >= 0) {
            BYTE* cur = *(BYTE**)(authority + 28 + b.targetSeat * 4);
            int curHp = 0;
            if (readPlayerAlive(cur, curHp)) {
                Vec3 op = readPlayerPos(cur);
                float d = validVec3(op) ? dist3(b.pos, op) : 999.0f;
                Vec3 enemyChest = { op.x, op.y + 0.85f, op.z };
                if (d <= maxPvpDist && hasLineOfSight(myEye, enemyChest)) {
                    bestTarget = b.targetSeat;
                    bestTargetPos = op;
                    bestTargetDist = d;
                    bestTargetLos = true;
                } else {
                    doFullScan = true;
                }
            } else {
                doFullScan = true;
            }
        }
        if (doFullScan) {
            b.targetScanTimer = 0.16f + b.rng.nextFloat01() * 0.08f;
            float bestScore = -1e8f;
            for (int s = 0; s < kMaxMatchPlayers; ++s) {
                if (s == b.seat || !(plan.fullMask & (1u << s))) continue;
                BYTE* other = *(BYTE**)(authority + 28 + s * 4);
                int otherHp = 0;
                if (!readPlayerAlive(other, otherHp)) continue;
                int otherTeam = *(int*)(other + 68);
                if (mode != 4 && otherTeam == b.team) continue;

                Vec3 op = readPlayerPos(other);
                if (!validVec3(op)) continue;
                float d = dist3(b.pos, op);
                if (d > maxPvpDist) continue;

                Vec3 enemyChest = { op.x, op.y + 0.85f, op.z };
                bool los = hasLineOfSight(myEye, enemyChest);
                int coins = (mode == 4) ? readPlayerCoins(other) : 0;
                float score = evaluateTargetScore(d, los, otherHp, coins, mode == 4, idealDist);
                if (s == b.targetSeat && los) score += 15.0f;
                if (score > bestScore) {
                    bestScore = score;
                    bestTarget = s;
                    bestTargetPos = op;
                    bestTargetDist = d;
                    bestTargetLos = los;
                }
            }
        }
        bestTargetAim = { bestTargetPos.x, bestTargetPos.y + b.pvpAimOffsetY, bestTargetPos.z };
        }

        if (bestTarget != b.targetSeat) {
            b.targetSeat = bestTarget;
            if (bestTarget >= 0) {
                b.reactionTimer = (mode == 6) ? (0.04f + b.rng.nextFloat01() * 0.06f)
                                              : (0.30f + b.rng.nextFloat01() * 0.26f);
                b.burstRemaining = 0;
                if (mode != 6) {
                    b.pvpRecoil = {};
                    b.pvpAimOffsetY = computePvpAimHeightOffset(bestTargetDist, b.rng.nextSigned());
                }
            }
        }

        // Compute desired movement direction & aim angles.
        float desiredDirX = 0.0f, desiredDirZ = 0.0f;
        float desiredYaw = b.yawDeg;
        float desiredPitch = 0.0f;
        bool wantMove = false;

        if (b.targetSeat >= 0) {
            // Combat mode: face target, strafe, manage engagement distance, fire bursts.
            float originArr[3] = { myEye.x, myEye.y, myEye.z };
            float chestArr[3] = { bestTargetAim.x, bestTargetAim.y, bestTargetAim.z };
            computeAimAngles(originArr, chestArr, desiredPitch, desiredYaw);

            b.strafeTimer -= dt;
            if (b.strafeTimer <= 0.0f) {
                b.strafeSign = (b.rng.nextFloat01() < 0.5f) ? 1.0f : -1.0f;
                b.strafeTimer = 0.85f + b.rng.nextFloat01() * 1.15f;
            }

            float dx = bestTargetPos.x - b.pos.x;
            float dz = bestTargetPos.z - b.pos.z;
            float hd = sqrtf(dx * dx + dz * dz);
            if (hd > 0.05f) {
                float fwdX = dx / hd, fwdZ = dz / hd;
                float rightX = fwdZ, rightZ = -fwdX;
                float radial = 0.0f;
                const float minEngDist = (mode == 6) ? (tune.idealMinDist * 0.65f) : tune.idealMinDist;
                if (bestTargetDist > tune.idealMaxDist) radial = 0.85f;
                else if (bestTargetDist < minEngDist) radial = -0.75f;
                desiredDirX = fwdX * radial + rightX * (0.78f * b.strafeSign);
                desiredDirZ = fwdZ * radial + rightZ * (0.78f * b.strafeSign);
                float len = sqrtf(desiredDirX * desiredDirX + desiredDirZ * desiredDirZ);
                if (len > 0.01f) {
                    desiredDirX /= len;
                    desiredDirZ /= len;
                    wantMove = true;
                }
            } else {
                // Separate immediately if spawned stacked on top of an opponent.
                float rad = wrapAngleDeg(b.yawDeg + 90.0f * b.strafeSign) * kDegToRad;
                desiredDirX = sinf(rad);
                desiredDirZ = cosf(rad);
                wantMove = true;
            }
        } else {
            // Patrol / objective navigation mode (with native PVE portal travel).
            if (channelingTeleport) {
                wantMove = false;
                b.portalStallTimer = 0.0f;
            } else {
                b.goalTimer -= dt;
                const float arrivalDist = b.portalActive ? 0.45f : ((b.seekingAmmo || b.seekingHealth) ? 0.65f : 2.2f);
                if (!b.hasMoveGoal || b.goalTimer <= 0.0f || (!b.portalActive && distXZ(b.pos, b.moveGoal) < arrivalDist)) {
                    pickNextPatrolGoal(b, wantAmmo, wantHealth);
                }
                if (b.portalActive && isWithinPortalTriggerVolume(b.pos, b.portalSource)) {
                    if (b.teleportCooldown <= 0.0f) {
                        sendTeleportAction(b);
                        if (*(BYTE*)(unit + 0xF8) != 0) {
                            b.wasChannelingTeleport = true;
                            b.teleportCooldown = 1.5f;
                            b.portalStallTimer = 0.0f;
                        } else {
                            // Retail StartTeleport rejected (e.g., edge of 3.0f sphere); retry shortly
                            // while stepping directly onto exact portal center (x, z).
                            b.teleportCooldown = 0.25f;
                        }
                    }
                    if (*(BYTE*)(unit + 0xF8) == 0) {
                        b.portalStallTimer += dt;
                        float dx = b.portalSource.x - b.pos.x;
                        float dz = b.portalSource.z - b.pos.z;
                        float hd = sqrtf(dx * dx + dz * dz);
                        if (hd > 0.18f) {
                            desiredDirX = dx / hd;
                            desiredDirZ = dz / hd;
                            desiredYaw = atan2f(dx, dz) * kRadToDeg;
                            wantMove = true;
                        } else {
                            wantMove = false;
                        }
                        if (b.portalStallTimer > 2.5f) {
                            b.blockedPortalIndex = b.portalIndex;
                            b.blockedPortalTimer = 4.0f;
                            b.portalActive = false;
                            b.portalIndex = -1;
                            b.portalStallTimer = 0.0f;
                            b.hasMoveGoal = false;
                        }
                    } else {
                        wantMove = false;
                    }
                } else if (b.hasMoveGoal) {
                    // If a bot ends up directly underneath an elevated portal (e.g.
                    // lower floor y=0.3 beneath Cancer's y=5.65 portal pillar), steer
                    // outward toward a higher deck/staircase rather than freezing below it.
                    if (mode == 6 && b.portalActive && b.climbOutTimer <= 0.0f &&
                        distXZ(b.pos, b.portalSource) < 3.5f && b.portalSource.y - b.pos.y > 2.2f) {
                        bool foundRamp = false;
                        Vec3 bestHigh = {};
                        float bestScore = -1e9f;
                        for (int sample = 0; sample < 16; ++sample) {
                            const float ang = (float)b.seat * 2.39996323f + (float)sample * (6.28318531f / 16.0f);
                            for (float rad : { 14.0f, 24.0f, 34.0f }) {
                                Vec3 cand = { b.pos.x + sinf(ang) * rad, b.pos.y, b.pos.z + cosf(ang) * rad };
                                float gy = b.pos.y;
                                if (probeGroundDepth(cand.x, b.pos.y + 9.0f, cand.z, 12.0f, gy) &&
                                    gy > b.pos.y + 2.0f && gy <= b.portalSource.y + 4.0f) {
                                    float sc = gy * 3.0f - rad * 0.4f;
                                    if (sc > bestScore) { bestScore = sc; bestHigh = { cand.x, gy, cand.z }; foundRamp = true; }
                                }
                            }
                        }
                        if (foundRamp) {
                            b.climbOutGoal = bestHigh;
                            b.climbOutTimer = 7.0f;
                            b.avoidTimer = 0.0f;
                            b.wallFollowTimer = 0.0f;
                        }
                    }
                    Vec3 navTarget = (b.climbOutTimer > 0.0f) ? b.climbOutGoal : b.moveGoal;
                    if (b.climbOutTimer > 0.0f && (b.pos.y >= b.portalSource.y - 1.8f || distXZ(b.pos, b.climbOutGoal) < 2.0f)) {
                        b.climbOutTimer = 0.0f;
                        navTarget = b.moveGoal;
                    }
                    if (b.gliding) navTarget = b.glideTarget;
                    float dx = navTarget.x - b.pos.x;
                    float dz = navTarget.z - b.pos.z;
                    float hd = sqrtf(dx * dx + dz * dz);
                    if (hd > (b.portalActive ? 0.15f : 0.25f)) {
                        float baseYaw = atan2f(dx, dz) * kRadToDeg;
                        // When actively hugging a wide wall/divider, keep the wall-follow
                        // heading until the direct goal direction actually opens up again
                        // (prevents oscillating left-right in front of 10-20m wide walls).
                        if (!b.gliding && b.wallFollowTimer > 0.0f && b.avoidTimer > 0.0f) {
                            float directRad = baseYaw * kDegToRad;
                            if (canStepDirection(b.pos, sinf(directRad), cosf(directRad), 1.35f, false)) {
                                b.avoidTimer = 0.0f;
                                b.wallFollowTimer = 0.0f;
                            } else if (b.avoidTimer < 0.35f) {
                                b.avoidTimer = 0.65f;
                            }
                        }
                        float navYaw = b.gliding ? baseYaw
                            : wrapAngleDeg(baseYaw + (b.avoidTimer > 0.0f ? b.avoidYawOffsetDeg : 0.0f));
                        float rad = navYaw * kDegToRad;
                        desiredDirX = sinf(rad);
                        desiredDirZ = cosf(rad);
                        desiredYaw = navYaw;
                        desiredPitch = 0.0f;
                        wantMove = true;
                    }
                }
            }
        }

        // Soft teammate separation steering in PVE so 15 teammates fan out cleanly
        // through narrow corridors and platforms (suppressed right on portal pads).
        if (mode == 6 && wantMove && !b.airborne && !(b.portalActive && distXZ(b.pos, b.portalSource) < 1.8f)) {
            float repX = 0.0f, repZ = 0.0f;
            for (int seat = 0; seat < kMaxMatchPlayers; ++seat) {
                if (seat == b.seat || !(plan.fullMask & (1u << seat))) continue;
                BYTE* other = *(BYTE**)(authority + 28 + seat * 4);
                int ohp = 0;
                if (!readPlayerAlive(other, ohp)) continue;
                Vec3 op = (bots[seat].active && bots[seat].hasSyncedPos) ? bots[seat].pos : readPlayerPos(other);
                if (!validVec3(op) || fabsf(op.y - b.pos.y) > 1.8f) continue;
                float sx = b.pos.x - op.x;
                float sz = b.pos.z - op.z;
                float d = sqrtf(sx * sx + sz * sz);
                if (d > 0.02f && d < 1.25f) {
                    float w = (1.25f - d) / 1.25f;
                    repX += (sx / d) * w;
                    repZ += (sz / d) * w;
                }
            }
            float repLen = sqrtf(repX * repX + repZ * repZ);
            if (repLen > 0.01f) {
                desiredDirX += (repX / repLen) * 0.38f;
                desiredDirZ += (repZ / repLen) * 0.38f;
                float nLen = sqrtf(desiredDirX * desiredDirX + desiredDirZ * desiredDirZ);
                if (nLen > 0.01f) {
                    desiredDirX /= nLen;
                    desiredDirZ /= nLen;
                }
            }
        }

        // Smoothly rotate bot toward desired yaw/pitch.
        float maxTurn = b.skillTurnRate * dt;
        b.yawDeg = stepAngleDeg(b.yawDeg, desiredYaw, maxTurn);
        b.pitchDeg = stepAngleDeg(b.pitchDeg, desiredPitch, maxTurn * 0.85f);

        // Allow intentional descent only when routing to a lower portal landing
        // (e.g. tele_Pisces 69.5m -> Pisces_top 56.2m); never jump off Sagittarius's
        // upper sniper deck (y=21.2) chasing lower-floor NPCs (y=4.89) where no stairs return.
        float goalTargetY = b.pos.y;
        bool allowDrop = false;
        if (mode == 6 && b.portalActive && b.targetSeat < 0 && b.hasMoveGoal && b.moveGoal.y < b.pos.y - 2.5f) {
            allowDrop = true;
            goalTargetY = b.moveGoal.y;
        }
        // Naruto's roof -> terrace is 2.822m, exceeding the old 2.4m
        // guard. Permit bounded descents onto probed solid ground; existing
        // gravity and landing integration still perform the actual fall.
        const bool pvpDescent = mode != 6 && wantMove;
        if (pvpDescent) allowDrop = true;
        const float dropFloorMinY = pvpDescent ? b.pos.y - 4.5f : goalTargetY - 8.0f;

        // Trigger native Patrix paper-glide when heading to an elevated/across-moat
        // portal (Cancer 6.5m moat at z=86->94, or Pisces 36m glide y=69.5->54.8)
        // with clear aerial line of sight and a drop-off directly ahead.
        if (mode == 6 && wantMove && b.portalActive && b.targetSeat < 0 && !b.gliding && b.climbOutTimer <= 0.0f) {
            const float pDistXZ = distXZ(b.pos, b.portalSource);
            if (pDistXZ >= 2.5f && pDistXZ <= 48.0f && b.pos.y >= b.portalSource.y - 1.85f &&
                (b.airborne || b.jumpCooldown <= 0.0f)) {
                float pDirX = (b.portalSource.x - b.pos.x) / pDistXZ;
                float pDirZ = (b.portalSource.z - b.pos.z) / pDistXZ;
                float aheadG = b.pos.y;
                const bool gapAhead = b.airborne ||
                    !probeGround(b.pos.x + pDirX * 1.15f, b.pos.y, b.pos.z + pDirZ * 1.15f, aheadG) ||
                    (b.pos.y - aheadG > 2.2f);
                if (gapAhead &&
                    hasLineOfSight({ b.pos.x, b.pos.y + 1.15f, b.pos.z },
                                   { b.portalSource.x, b.portalSource.y + 0.35f, b.portalSource.z })) {
                    b.gliding = true;
                    b.glideTarget = b.portalSource;
                    b.glideTimer = 14.0f;
                    b.airborne = true;
                    if (b.vel.y < 0.0f || b.pos.y < b.portalSource.y + 2.0f) {
                        b.vel.y = (b.pos.y < b.portalSource.y + 2.0f) ? 7.6f : 1.0f;
                    }
                    b.jumpCooldown = 1.8f;
                    b.avoidTimer = 0.0f;
                    b.wallFollowTimer = 0.0f;
                    desiredDirX = pDirX;
                    desiredDirZ = pDirZ;
                    desiredYaw = atan2f(pDirX, pDirZ) * kRadToDeg;
                    ++b.jumpsTriggered;
                }
            }
        }
        if (b.gliding && b.glideTimer <= 0.0f) b.gliding = false;

        // Obstacle avoidance & ground-clamped / gravity-integrated movement.
        float moveSpeed = b.gliding ? 3.70f
            : ((b.targetSeat >= 0 && activeSlot != 2) ? (tune.moveSpeed * 0.88f) : tune.moveSpeed);
        float stepProbeDist = 1.35f;
        if (b.portalActive && b.targetSeat < 0) {
            // Prevent a fixed 1.35m probe from overshooting a wall-backed portal pad
            // (such as Cancer / Virgo / Libra gate frames) into the wall behind it.
            float pDist = distXZ(b.pos, b.portalSource);
            if (pDist < 2.2f) {
                stepProbeDist = pDist - 0.05f;
                if (stepProbeDist < 0.45f) stepProbeDist = 0.45f;
                if (stepProbeDist > 1.35f) stepProbeDist = 1.35f;
            }
        }
        float vx = 0.0f, vz = 0.0f;
        bool wallBlockedAirborne = false;
        if (wantMove) {
            float dirX = desiredDirX, dirZ = desiredDirZ;
            if (b.airborne) {
                // Keep horizontal wall collision active while airborne so bots cannot clip walls behind crates.
                float rayY = b.pos.y + 0.90f;
                if (b.climbingStep && b.climbTargetY + 0.65f > rayY) rayY = b.climbTargetY + 0.65f;
                Vec3 airStart = { b.pos.x, rayY, b.pos.z };
                Vec3 airAhead = { b.pos.x + dirX * 1.10f, rayY, b.pos.z + dirZ * 1.10f };
                Vec3 wallHit = {}; float wallDist = 0.0f;
                if (rayCastMap(airStart, airAhead, wallHit, wallDist) && wallDist < 0.95f) {
                    wallBlockedAirborne = true;
                }
            } else if (!canStepDirection(b.pos, dirX, dirZ, stepProbeDist, allowDrop, dropFloorMinY)) {
                // If blocked by a low crate/step (0.25m..1.50m) with clear headroom above it, hop over.
                if (b.jumpCooldown <= 0.0f) {
                    float stepGroundY = b.pos.y;
                    if (probeGround(b.pos.x + dirX * 1.15f, b.pos.y + 1.35f, b.pos.z + dirZ * 1.15f, stepGroundY) &&
                        stepGroundY > b.pos.y + 0.25f && stepGroundY <= b.pos.y + 1.50f) {
                        Vec3 upperStart = { b.pos.x, stepGroundY + 0.80f, b.pos.z };
                        Vec3 upperEnd = { b.pos.x + dirX * 1.35f, stepGroundY + 0.80f, b.pos.z + dirZ * 1.35f };
                        Vec3 upperHit = {}; float upperDist = 0.0f;
                        if (!rayCastMap(upperStart, upperEnd, upperHit, upperDist) || upperDist >= 1.15f) {
                            b.vel.y = 7.6f; // Apex = 7.6^2 / (2*20) = 1.444m; clears <=1.50m ledge cleanly
                            b.airborne = true;
                            b.climbingStep = true;
                            b.climbTargetY = stepGroundY;
                            b.jumpCooldown = 1.6f;
                            ++b.jumpsTriggered;
                        }
                    }
                }
                // Two-stage persistent wall-following escape: lock a consistent
                // left/right wrap side for up to 5.5s (~18m) so bots cleanly clear
                // wide palace walls (e.g. Cancer's 15m divider) instead of oscillating.
                if (b.wallFollowTimer <= 0.0f) {
                    b.wallFollowSign = (b.seat % 2 == 0) ? 1.0f : -1.0f;
                    b.wallFollowTimer = 5.5f;
                }
                const float ws = b.wallFollowSign;
                const float probeAngles[9] = {
                    35.0f * ws, 70.0f * ws, 105.0f * ws, 140.0f * ws,
                    -35.0f * ws, -70.0f * ws, -105.0f * ws, -140.0f * ws, 180.0f
                };
                static constexpr float kProbeDists[2] = { 1.35f, 0.75f };
                // Always measure wall-follow offsets relative to the goal direction when
                // patrolling so repeated blocks don't spiral in circles.
                float refYaw = atan2f(dirX, dirZ) * kRadToDeg;
                if (b.targetSeat < 0 && b.hasMoveGoal) {
                    float gdx = b.moveGoal.x - b.pos.x;
                    float gdz = b.moveGoal.z - b.pos.z;
                    if (gdx * gdx + gdz * gdz > 0.04f) refYaw = atan2f(gdx, gdz) * kRadToDeg;
                }
                bool escaped = b.airborne;
                for (int stage = 0; stage < 2 && !escaped; ++stage) {
                    for (float off : probeAngles) {
                        float tryYaw = wrapAngleDeg(refYaw + off);
                        float rad = tryYaw * kDegToRad;
                        float tx = sinf(rad), tz = cosf(rad);
                        if (canStepDirection(b.pos, tx, tz, kProbeDists[stage], allowDrop, dropFloorMinY)) {
                            dirX = tx; dirZ = tz;
                            b.avoidYawOffsetDeg = off;
                            b.avoidTimer = (stage == 0) ? 0.90f : 0.65f;
                            if (off * ws < 0.0f && fabsf(off) < 175.0f) {
                                // Only opposite side was open (corner dead-end): commit to it.
                                b.wallFollowSign = -ws;
                                b.wallFollowTimer = 5.5f;
                            }
                            escaped = true;
                            break;
                        }
                    }
                }
                if (!escaped) {
                    b.wallFollowSign = -b.wallFollowSign;
                    b.wallFollowTimer = 5.5f;
                    b.strafeSign = -b.strafeSign;
                    pickNextPatrolGoal(b, wantAmmo, wantHealth);
                    wantMove = false;
                }
            }
            if (wantMove) {
                vx = dirX * moveSpeed;
                vz = dirZ * moveSpeed;
            }
        }

        const float probeRefY = b.airborne ? (b.pos.y + b.vel.y * dt) : b.pos.y;
        float nextGroundY = b.pos.y, curGroundY = b.pos.y;
        bool hasNextGround = probeGround(b.pos.x + vx * dt, probeRefY, b.pos.z + vz * dt, nextGroundY);
        if (!hasNextGround && allowDrop) {
            hasNextGround = probeGroundDepth(b.pos.x + vx * dt, probeRefY, b.pos.z + vz * dt, 42.0f, nextGroundY) &&
                            nextGroundY >= dropFloorMinY;
        }
        bool hasCurGround = probeGround(b.pos.x, probeRefY, b.pos.z, curGroundY);
        if (!hasCurGround && b.airborne && mode == 6) {
            hasCurGround = probeGroundDepth(b.pos.x, probeRefY, b.pos.z, 42.0f, curGroundY);
        }
        if (!b.airborne && (!hasCurGround || b.pos.y > curGroundY + 0.25f) && log) {
            fprintf(log, "Bot unsupported spawn/floor seat=%d pos=%.3f,%.3f,%.3f floorFound=%d floor=%.3f gravity=1\n",
                    b.seat, b.pos.x, b.pos.y, b.pos.z, hasCurGround ? 1 : 0, curGroundY);
            fflush(log);
        }
        MotionStepResult stepped = b.gliding
            ? integrateBotGlide(b.pos, b.vel, b.glideTarget, vx, vz, dt,
                                wallBlockedAirborne, hasNextGround, nextGroundY, hasCurGround, curGroundY)
            : integrateBotMotion(b.pos, b.vel, b.airborne, vx, vz, dt,
                                 wallBlockedAirborne, hasNextGround, nextGroundY, hasCurGround, curGroundY);
        b.pos = stepped.pos;
        b.vel = stepped.vel;
        b.airborne = stepped.airborne;
        if (!b.airborne) {
            b.climbingStep = false;
            b.gliding = false;
        }
        if (!stepped.horizontalAccepted && !b.airborne) {
            if (b.targetSeat < 0) pickNextPatrolGoal(b, wantAmmo, wantHealth);
            else b.strafeSign = -b.strafeSign;
        }

        // Stuck detection with escalating escape (turn, jump, portal blacklist).
        if (distXZ(b.pos, b.stuckAnchor) > 1.2f) {
            b.stuckAnchor = b.pos;
            b.stuckTimer = 0.0f;
            b.stuckStreak = 0;
        } else if (wantMove) {
            b.stuckTimer += dt;
            if (b.stuckTimer > 1.4f) {
                b.stuckTimer = 0.0f;
                ++b.stuckStreak;
                if (b.portalActive && b.stuckStreak >= 2) {
                    b.blockedPortalIndex = b.portalIndex;
                    b.blockedPortalTimer = 4.0f;
                }
                if (b.stuckStreak >= 2 && !b.airborne && b.jumpCooldown <= 0.0f) {
                    b.vel.y = 7.4f;
                    b.airborne = true;
                    b.jumpCooldown = 1.6f;
                    ++b.jumpsTriggered;
                }
                b.wallFollowSign = -b.wallFollowSign;
                b.wallFollowTimer = 5.5f;
                b.avoidYawOffsetDeg = 115.0f * b.wallFollowSign;
                b.avoidTimer = 1.2f;
                b.strafeSign = -b.strafeSign;
                pickNextPatrolGoal(b, wantAmmo, wantHealth);
            }
        }

        // Emit native movement + facing + animation sync.
        BYTE anim = computeMoveAnim(b.vel.x, b.vel.z, b.yawDeg, b.airborne);
        sendMoveSync(b, authPlayer, anim, needSnap);

        updateHeldItem(b, authPlayer, unit, dt);

        // Close-range melee swap (slot 2) & mid-range grenade throw (slot 3).
        if (b.targetSeat >= 0 && b.reloadWait <= 0.0f && b.grenadeReturnTimer <= 0.0f) {
            if (activeSlot == 2 && bestTargetDist > 4.2f && bestCombatSlot < 2) {
                sendSwitchWeaponAction(b, (BYTE)bestCombatSlot);
                activeSlot = bestCombatSlot;
                readSlotAmmo(activeSlot, magAmmo, reserveAmmo);
                b.fireCooldown = 0.30f;
            } else if (activeSlot != 2 && bestTargetDist < 2.6f && hasSlot2 &&
                       (magAmmo == 0 || (mode != 6 && b.rng.nextFloat01() < 0.12f))) {
                sendSwitchWeaponAction(b, 2);
                activeSlot = 2;
                b.fireCooldown = 0.25f;
            } else if (activeSlot <= 1 && b.grenadeCooldown <= 0.0f && bestTargetDist >= 9.5f && bestTargetDist <= 22.0f) {
                int grenMag = -1, grenRes = -1;
                if (readSlotAmmo(3, grenMag, grenRes) && grenMag > 0) {
                    sendSwitchWeaponAction(b, 3);
                    activeSlot = 3;
                    b.grenadeReturnTimer = 0.55f;
                    b.grenadeCooldown = 14.0f + b.rng.nextFloat01() * 8.0f;
                    b.fireCooldown = 0.18f;
                }
            }
        } else if (b.targetSeat < 0 && activeSlot == 2 && bestCombatSlot < 2) {
            sendSwitchWeaponAction(b, (BYTE)bestCombatSlot);
            activeSlot = bestCombatSlot;
        }

        // Execute weapon firing / melee slash / grenade throw if target is locked, in LOS, and aim is settled.
        if (shouldBotFireTarget(mode, b.targetSeat, bestTargetLos) && b.reloadWait <= 0.0f && b.reactionTimer <= 0.0f && b.fireCooldown <= 0.0f && (activeSlot >= 2 || magAmmo < 0 || magAmmo > 0)) {
            float yawErr = fabsf(angleDeltaDeg(b.yawDeg, desiredYaw));
            float pitchErr = fabsf(angleDeltaDeg(b.pitchDeg, desiredPitch));
            if (yawErr < 10.0f && pitchErr < 12.0f) {
                if (activeSlot == 3) {
                    int grenBefore = -1, grenResBefore = -1;
                    readSlotAmmo(3, grenBefore, grenResBefore);
                    float shotOrigin[3] = { b.pos.x, b.pos.y + 1.35f, b.pos.z };
                    float throwPitch = b.pitchDeg - 12.0f;
                    if (throwPitch < -60.0f) throwPitch = -60.0f;
                    float shotAngles[3] = { throwPitch, b.yawDeg, 0.0f };
                    sendFireAction(b, shotOrigin, shotAngles);
                    b.pendingGrenadeAmmoBefore = grenBefore;
                    b.pendingGrenadeVerifyTimer = 0.24f;
                    b.fireCooldown = 0.55f;
                    b.grenadeReturnTimer = 0.28f;
                } else if (activeSlot == 2) {
                    if (bestTargetDist <= 2.9f) {
                        float shotOrigin[3] = { b.pos.x, b.pos.y + 1.25f, b.pos.z };
                        float shotAngles[3] = { b.pitchDeg, b.yawDeg, 0.0f };
                        sendFireAction(b, shotOrigin, shotAngles);
                        ++b.meleeSwings;
                        b.fireCooldown = 0.50f;
                    }
                } else {
                    if (b.burstRemaining <= 0) {
                        int span = (tune.burstMax >= tune.burstMin) ? (tune.burstMax - tune.burstMin + 1) : 1;
                        b.burstRemaining = tune.burstMin + (int)(b.rng.nextU32() % (uint32_t)span);
                    }
                    if (mode == 6) {
                        float spread = tune.spreadDeg * b.skillSpreadScale * 0.50f;
                        float shotOrigin[3] = { b.pos.x, b.pos.y + 1.25f, b.pos.z };
                        float shotAngles[3] = {
                            b.pitchDeg + b.rng.nextSigned() * spread * 0.7f,
                            wrapAngleDeg(b.yawDeg + b.rng.nextSigned() * spread),
                            0.0f,
                        };
                        sendFireAction(b, shotOrigin, shotAngles);
                    } else {
                        const float horizSpeed = sqrtf(b.vel.x * b.vel.x + b.vel.z * b.vel.z);
                        const float spread = computePvpEffectiveSpreadDeg(curArch, b.skillSpreadScale, horizSpeed, b.airborne, b.pvpRecoil);
                        float shotPitch = b.pitchDeg - b.pvpRecoil.pitchClimbDeg + b.rng.nextSigned() * spread * 0.75f;
                        if (shotPitch < -80.0f) shotPitch = -80.0f;
                        if (shotPitch > 80.0f) shotPitch = 80.0f;
                        const float shotYaw = wrapAngleDeg(b.yawDeg + b.pvpRecoil.yawKickDeg + b.rng.nextSigned() * spread);
                        float shotOrigin[3] = { b.pos.x, b.pos.y + 1.18f, b.pos.z };
                        float shotAngles[3] = { shotPitch, shotYaw, 0.0f };
                        sendFireAction(b, shotOrigin, shotAngles);
                        applyPvpShotRecoil(b.pvpRecoil, curArch, b.rng.nextSigned());
                    }
                    --b.burstRemaining;
                    if (mode != 6 && b.burstRemaining <= 0) {
                        b.pvpAimOffsetY = computePvpAimHeightOffset(bestTargetDist, b.rng.nextSigned());
                    }
                    b.fireCooldown = (b.burstRemaining > 0)
                        ? tune.fireIntervalSec
                        : (tune.burstPauseSec + b.rng.nextFloat01() * (mode == 6 ? 0.08f : 0.30f));
                }
            }
        }
    }

public:
    void setHumanSpawnCallback(HumanSpawnCallback cb) { onHumanSpawn = cb; }
    void reset() { initialized = false; resumeExistingActors = true; }
    bool active() const { return initialized; }

    void init(BYTE* battleCore, BYTE* logicMgr, BYTE* authorityGm, BYTE* clientGm,
              const MatchRosterPlan& roster, int matchMode, int matchItemMode, FILE* logfile) {
        core = battleCore;
        logic = logicMgr;
        authority = authorityGm;
        visibleGm = clientGm;
        plan = roster;
        mode = matchMode;
        itemMode = matchItemMode;
        log = logfile;
        waypoints.clear();
        itemWaypoints.clear();
        pveTowers.clear();
        memset(towerMaxHp, 0, sizeof(towerMaxHp));
        pvePickups.clear();
        pvePickupScanTimer = 0.0f;
        portalWalkMatrixCount = 0;
        portalGraphHash = 0;
        totalTicks = 0;
        totalRayCasts = 0;
#ifdef REBORN_AI_SPAWN_QA
        qaRespawnDamageApplied = false;
        qaPalaceSweepStep = 0;
        qaPalaceSweepTimer = 0.0f;
#endif
        QueryPerformanceFrequency(&qpcFreq);
        QueryPerformanceCounter(&lastTickQpc);

        if (!core || !logic || !authority || (!plan.botMask && plan.humanCount < 2)) {
            initialized = false;
            return;
        }

        if (mode == 6) {
            collectPveTowers();
            collectPortals();
        }

        // Auto-harvest native spawn & item waypoints from the loaded map.
        harvestSpawnArray(0x5c, 0x64, false); // Team 0 spawns
        harvestSpawnArray(0x70, 0x78, false); // Team 1 spawns
        harvestSpawnArray(0x84, 0x8c, true);  // Item/pickup anchors A
        harvestSpawnArray(0x98, 0xa0, true);  // Item/pickup anchors B
        harvestSpawnArray(0xac, 0xb4, false); // FFA / generic spawns

        // Also include every spawned actor's initial map position as a safe anchor.
        for (int s = 0; s < kMaxMatchPlayers; ++s) {
            if (!(plan.fullMask & (1u << s))) continue;
            BYTE* p = *(BYTE**)(authority + 28 + s * 4);
            addWaypointUnique(waypoints, readPlayerPos(p));
        }

        // Clear every seat before checking occupancy, including higher human
        // seats and bots which have not been initialized in this round yet.
        for (auto& bot : bots) bot = {};
        for (int s = 0; s < kMaxMatchPlayers; ++s) {
            humanWasAlive[s] = false;
            if (!(plan.humanMask & (1u << s))) continue;
            int hp = 0;
            humanWasAlive[s] = readPlayerAlive(*(BYTE**)(authority + 28 + s * 4), hp);
            if (humanWasAlive[s] && !resumeExistingActors) syncHumanSpawn(s, true);
        }
        for (int s = 0; s < kMaxMatchPlayers; ++s) {
            if (!(plan.botMask & (1u << s))) continue;
            auto& b = bots[s];
            b.active = true;
            b.seat = s;
            b.team = plan.team[s];
            b.primaryArchetype = weaponArchetypeForIndex(plan.weapons[s][0]);
            b.rng.state = 0xA511E9B3u ^ (uint32_t)(GetTickCount() + (DWORD)(s * 2654435761u));
            b.skillTurnRate = (mode == 6 ? 380.0f : 175.0f) + b.rng.nextFloat01() * (mode == 6 ? 100.0f : 65.0f);
            b.skillSpreadScale = (mode == 6 ? 0.85f : 0.95f) + b.rng.nextFloat01() * 0.45f;
            if (mode != 6) {
                b.pvpRecoil = {};
                b.pvpAimOffsetY = computePvpAimHeightOffset(12.0f, b.rng.nextSigned());
            }
            b.strafeSign = (s % 2 == 0) ? 1.0f : -1.0f;
            b.strafeTimer = 0.6f + b.rng.nextFloat01() * 0.9f;
            b.targetScanTimer = 0.02f * (float)s;
            b.reactionTimer = 0.4f + b.rng.nextFloat01() * 0.4f;

            // Validate initial spawn position (handles Coin Mode maps lacking gm+0xac
            // or duplicate spawns stacked directly on another seat).
            BYTE* authPlayer = *(BYTE**)(authority + 28 + s * 4);
            Vec3 p = readPlayerPos(authPlayer);
            if (mode == 6) {
                // Group new-round teammates before the first rendered frame;
                // a handoff retains the checkpoint's existing positions.
                if (resumeExistingActors && validVec3(p)) {
                    int hp = 0;
                    b.pos = p;
                    b.hasSyncedPos = true;
                    b.wasAlive = readPlayerAlive(authPlayer, hp);
                    b.stuckAnchor = p;
                } else {
                    int hp = 0;
                    b.pos = p;
                    if (readPlayerAlive(authPlayer, hp)) {
                        if (placeNearHuman(b, b.pos)) {
                            b.hasSyncedPos = b.wasAlive = true;
                            b.stuckAnchor = b.pos;
                        }
                        sendMoveSync(b, authPlayer, 0x24, true);
                        if (onHumanSpawn) {
                            HumanSpawnSnapPacket pkt = {};
                            pkt.seat = (DWORD)s;
                            pkt.flags = 1u;
                            pkt.pos[0] = b.pos.x; pkt.pos[1] = b.pos.y; pkt.pos[2] = b.pos.z;
                            pkt.pitchDeg = b.pitchDeg; pkt.yawDeg = b.yawDeg;
                            onHumanSpawn(pkt);
                        }
                    }
                }
                continue;
            }
            int hp = 0;
            b.pos = p;
            if (readPlayerAlive(authPlayer, hp)) {
                placePvpSpawn(b, b.pos);
                b.hasSyncedPos = b.wasAlive = true;
                b.stuckAnchor = b.pos;
                // Retail Coin chooses authority and display spawns separately.
                // Sync even a valid spawn before ready-period frames are drawn.
                sendMoveSync(b, authPlayer, 0x24, true);
                if (onHumanSpawn) {
                    HumanSpawnSnapPacket pkt = {};
                    pkt.seat = (DWORD)s;
                    pkt.flags = 1u;
                    pkt.pos[0] = b.pos.x; pkt.pos[1] = b.pos.y; pkt.pos[2] = b.pos.z;
                    pkt.pitchDeg = b.pitchDeg; pkt.yawDeg = b.yawDeg;
                    onHumanSpawn(pkt);
                }
            }
        }

        resumeExistingActors = false;
        initialized = true;
        if (log) {
            fprintf(log, "PVP bots initialized mode=%d itemMode=%d humans=%d bots=%d total=%d fullMask=0x%lX botMask=0x%lX waypoints=%zu itemWaypoints=%zu\n",
                mode, itemMode, plan.humanCount, plan.botCount, plan.totalPlayers,
                (unsigned long)plan.fullMask, (unsigned long)plan.botMask,
                waypoints.size(), itemWaypoints.size());
            fflush(log);
        }
    }

    void tick(bool matchEnded) {
        if (!initialized || matchEnded || !authority || !logic) return;
        if (*(int*)(logic + 24) != 2) return; // Wait until simulation is active
        for (int s = 0; s < kMaxMatchPlayers; ++s) {
            if (!(plan.humanMask & (1u << s))) continue;
            int hp = 0;
            const bool alive = readPlayerAlive(*(BYTE**)(authority + 28 + s * 4), hp);
            if (alive && !humanWasAlive[s]) syncHumanSpawn(s, false);
            humanWasAlive[s] = alive;
        }
        if (!plan.botMask) return;
        // The logic manager is already connected during retail's ready period;
        // only GameManager state 0 allows movement and combat. Also covers TDM
        // intermissions, without advancing AI cooldowns through a paused round.
        if (*(int*)(authority + 392) != 0) {
            QueryPerformanceCounter(&lastTickQpc);
            return;
        }

        LARGE_INTEGER now = {};
        QueryPerformanceCounter(&now);
        if (qpcFreq.QuadPart <= 0) return;
        double elapsedSec = (double)(now.QuadPart - lastTickQpc.QuadPart) / (double)qpcFreq.QuadPart;
        if (elapsedSec < 0.033) return; // ~30 Hz AI tick, frame-rate independent
        lastTickQpc = now;

        float dt = (float)elapsedSec;
        if (dt < 0.01f) dt = 0.01f;
        if (dt > 0.10f) dt = 0.10f;

        ++totalTicks;
        if (mode == 6) {
            collectNpcTargets();
            collectPveTowers();
            collectPortals();
            collectPvePickups(dt);
        }
#ifdef REBORN_AI_SPAWN_QA
        char respawnFixture[2] = {};
        if (mode == 6 && totalTicks >= 240 && !qaRespawnDamageApplied && !npcTargets.empty() &&
            GetEnvironmentVariableA("REBORN_QA_AI_RESPAWN_FIXTURE", respawnFixture, sizeof(respawnFixture))) {
            int seat = kMaxMatchPlayers - 1;
            while (seat >= 0 && !(plan.botMask & (1u << seat))) --seat;
            BYTE* player = seat >= 0 ? *(BYTE**)(authority + 28 + seat * 4) : nullptr;
            BYTE* unit = player ? *(BYTE**)(player + 172) : nullptr;
            int before = 0;
            // Verified against patrix_md.dll 0x10032D94 & 0x100337CB:
            // PVE monster attacker ID is 0x32 (50), and CPlayer::OnEvent(5) death
            // counting runs only when unit+0x80 (lifeState) == 0 (not teleporting/shielded).
            if (unit && readPlayerAlive(player, before) && *(int*)(unit + 0x80) == 0 && *(BYTE*)(unit + 0xF8) == 0) {
                qaRespawnDamageApplied = true;
                // QA-only, native monster damage on the simulation thread. All
                // death, countdown and respawn work remains with the engine.
                using Damage = void (__thiscall*)(void*,void*,unsigned,void*,void*,int,int,int,unsigned,int,int,int,int,int);
                float hit[3] = {};
                ((Damage)(core + 0x32d20))(unit,unit,100000,hit,hit,0,50,seat,100,0,0,0,0,0);
                int after = 0; readPlayerAlive(player, after);
                if (log) { fprintf(log,"AI_SPAWN_QA native_damage seat=%d before=%d after=%d life=%d fixture=1\n",
                                   seat,before,after,*(int*)(unit+128)); fflush(log); }
            }
        }
        // QA-only multi-palace/narrow-location sweep: parses semicolon-separated x,y,z anchors
        // from REBORN_QA_AI_ANCHOR_POS to exercise production placeNearHuman, movement, and native
        // portal routing across all 12 Zodiac palaces and tight spots in a single live session.
        char anchorList[2048] = {};
        if (mode == 6 && totalTicks >= 15 &&
            GetEnvironmentVariableA("REBORN_QA_AI_ANCHOR_POS", anchorList, sizeof(anchorList)) > 0) {
            char stepSecBuf[32] = {};
            float stepSec = 8.0f;
            if (GetEnvironmentVariableA("REBORN_QA_AI_SWEEP_SEC", stepSecBuf, sizeof(stepSecBuf)) > 0) {
                float parsed = (float)atof(stepSecBuf);
                if (parsed >= 2.0f && parsed <= 60.0f) stepSec = parsed;
            }
            std::vector<Vec3> anchors;
            const char* cursor = anchorList;
            while (cursor && *cursor) {
                float ax = 0.0f, ay = 0.0f, az = 0.0f;
                if (sscanf(cursor, "%f,%f,%f", &ax, &ay, &az) == 3) anchors.push_back({ ax, ay, az });
                const char* semi = strchr(cursor, ';');
                cursor = semi ? (semi + 1) : nullptr;
            }
            qaPalaceSweepTimer -= dt;
            if (qaPalaceSweepTimer <= 0.0f && qaPalaceSweepStep <= (int)anchors.size()) {
                if (qaPalaceSweepStep > 0) {
                    int movedBots = 0, totalBots = 0;
                    unsigned long sumTeleports = 0, sumShots = 0;
                    for (int s = 0; s < kMaxMatchPlayers; ++s) {
                        if (!bots[s].active) continue;
                        ++totalBots;
                        sumTeleports += bots[s].teleportsSent;
                        sumShots += bots[s].shotsFired;
                        if (dist3(bots[s].pos, qaSweepStartPos[s]) > 0.8f || bots[s].teleportsSent > 0) ++movedBots;
                    }
                    if (log) {
                        fprintf(log, "AI_SPAWN_QA sweep_post step=%d moved=%d/%d teleports=%lu shots=%lu\n",
                                qaPalaceSweepStep - 1, movedBots, totalBots, sumTeleports, sumShots);
                        fflush(log);
                    }
                }
                if (qaPalaceSweepStep == 0 && log && portals.size() >= 33u) {
                    fprintf(log, "AI_SPAWN_QA portal_links p18_32=%d p19_32=%d p20_32=%d p24_0=%d p30_0=%d\n",
                            portalWalkMatrix[18][32] ? 1 : 0, portalWalkMatrix[19][32] ? 1 : 0,
                            portalWalkMatrix[20][32] ? 1 : 0, portalWalkMatrix[24][0] ? 1 : 0,
                            portalWalkMatrix[30][0] ? 1 : 0);
                    fflush(log);
                }
                if (qaPalaceSweepStep < (int)anchors.size()) {
                    Vec3 anchor = anchors[(size_t)qaPalaceSweepStep];
                    float g = anchor.y;
                    if (probeGround(anchor.x, anchor.y + 1.0f, anchor.z, g)) anchor.y = g;
                    float posArr[3] = { anchor.x, anchor.y, anchor.z };
                    BYTE* authHuman = *(BYTE**)(authority + 28);
                    if (authHuman) ((int (__thiscall*)(void*, void*, int))(core + 0x264e0))(authHuman, posArr, 0);
                    if (visibleGm) {
                        BYTE* visHuman = *(BYTE**)(visibleGm + 28);
                        if (visHuman) ((int (__thiscall*)(void*, void*, int))(core + 0x264e0))(visHuman, posArr, 0);
                    }
                    for (int s = 0; s < kMaxMatchPlayers; ++s) {
                        if (!bots[s].active) continue;
                        bots[s].hasSyncedPos = false;
                    }
                    int placedCount = 0, botTotal = 0;
                    float maxAnchorDist = 0.0f;
                    Vec3 placedPos[kMaxMatchPlayers] = {};
                    bool placedMask[kMaxMatchPlayers] = {};
                    for (int s = 0; s < kMaxMatchPlayers; ++s) {
                        if (!bots[s].active) continue;
                        ++botTotal;
                        BYTE* ap = *(BYTE**)(authority + 28 + s * 4);
                        bots[s].pos = anchor;
                        bool ok = placeNearHuman(bots[s], bots[s].pos);
                        bots[s].hasSyncedPos = true;
                        bots[s].wasAlive = true;
                        bots[s].vel = {};
                        bots[s].airborne = false;
                        bots[s].stuckAnchor = bots[s].pos;
                        qaSweepStartPos[s] = bots[s].pos;
                        bots[s].stuckTimer = 0.0f;
                        bots[s].stuckStreak = 0;
                        bots[s].portalActive = false;
                        bots[s].wasChannelingTeleport = false;
                        bots[s].teleportCooldown = 0.25f;
                        bots[s].recentReturnTimer = 0.0f;
                        bots[s].blockedPortalTimer = 0.0f;
                        bots[s].hasMoveGoal = false;
                        if (ap) sendMoveSync(bots[s], ap, 0x24, true);
                        if (ok) {
                            ++placedCount;
                            placedPos[s] = bots[s].pos;
                            placedMask[s] = true;
                            float d = dist3(bots[s].pos, anchor);
                            if (d > maxAnchorDist) maxAnchorDist = d;
                        }
                    }
                    float minSep = 999.0f;
                    for (int i = 0; i < kMaxMatchPlayers; ++i) {
                        if (!placedMask[i]) continue;
                        float dh = distXZ(placedPos[i], anchor);
                        if (fabsf(placedPos[i].y - anchor.y) < 1.8f && dh < minSep) minSep = dh;
                        for (int j = i + 1; j < kMaxMatchPlayers; ++j) {
                            if (!placedMask[j]) continue;
                            if (fabsf(placedPos[i].y - placedPos[j].y) < 1.8f) {
                                float dp = distXZ(placedPos[i], placedPos[j]);
                                if (dp < minSep) minSep = dp;
                            }
                        }
                    }
                    if (log) {
                        fprintf(log, "AI_SPAWN_QA sweep step=%d anchor=%.3f,%.3f,%.3f placed=%d/%d minSep=%.3f maxDist=%.3f\n",
                                qaPalaceSweepStep, anchor.x, anchor.y, anchor.z, placedCount, botTotal, minSep, maxAnchorDist);
                        fflush(log);
                    }
                }
                ++qaPalaceSweepStep;
                qaPalaceSweepTimer = stepSec;
            }
        }
#endif
        for (int s = 0; s < kMaxMatchPlayers; ++s) {
            if (bots[s].active) updateSingleBot(bots[s], dt);
        }
    }

    void logSummary(FILE* out) const {
        if (!initialized || !out) return;
        unsigned long totalMoves = 0, totalShots = 0, totalReloads = 0, totalRespawns = 0;
        unsigned long totalGrenades = 0, totalMelee = 0, totalJumps = 0, totalTeleports = 0, totalAmmoPickups = 0;
        for (int s = 0; s < kMaxMatchPlayers; ++s) {
            if (!bots[s].active) continue;
            totalMoves += bots[s].movesSent;
            totalShots += bots[s].shotsFired;
            totalReloads += bots[s].reloadsSent;
            totalRespawns += bots[s].respawns;
            totalGrenades += bots[s].grenadesThrown;
            totalMelee += bots[s].meleeSwings;
            totalJumps += bots[s].jumpsTriggered;
            totalTeleports += bots[s].teleportsSent;
            totalAmmoPickups += bots[s].ammoPickups;
        }
        fprintf(out, "PVP bots summary ticks=%lu rayCasts=%lu moves=%lu shots=%lu reloads=%lu respawns=%lu grenades=%lu melee=%lu jumps=%lu teleports=%lu ammoPickups=%lu\n",
            totalTicks, totalRayCasts, totalMoves, totalShots, totalReloads, totalRespawns, totalGrenades, totalMelee, totalJumps, totalTeleports, totalAmmoPickups);
        fflush(out);
    }
};

} // namespace bots
} // namespace reborn
