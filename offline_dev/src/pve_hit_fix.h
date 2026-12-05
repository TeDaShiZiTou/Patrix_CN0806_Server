#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

namespace reborn {

// Build provenance: retail patrix_md.dll (version 08061301, x86,
// SHA-256 a34aab2445cf2be4db0368f377f2a6fb3b8d484578bb65691114d021bc55c05d).
//
// Root cause of unhittable PVE enemies:
//   CPVEManager::SpawnMonster (RVA 0x3C8A6) calls CPlayerNode::SetIds(npcId, 0x32, 0x0A),
//   storing node+0x189C = npcId (0, 1, 2, ...) and node+0x18A0 = 0x32 (NPC tag).
//   Players store node+0x189C = roleId (0 in Solo PVE, account ID in Coop) and
//   node+0x18A0 = seat (0..15). Player bullets store bullet+0xB8 = roleId and
//   bullet+0xBC = seat; NPC bullets store bullet+0xB8 = npcId and bullet+0xBC = 0x32.
//
//   Six weapon collision loops in patrix_md.dll filter self-hits using ONLY
//   [targetNode + 0x189C] == [bullet + 0xB8] without comparing [targetNode + 0x18A0]
//   against [bullet + 0xBC]. Consequently, any NPC whose npcId equals a player's roleId
//   (such as Wave 1 NPC #0 in Solo PVE, or NPC #1/#2 in Coop PVE) is skipped as "self"
//   by every weapon from every angle with zero hit feedback, and its bullets pass through
//   that player. A seventh site (RVA 0x6426B) in the PVE NPC-bullet handler has the
//   matching omission on [targetNode + 0x18A0] == 0x32.
class PveHitSelfFilterFix {
    struct SiteSpec {
        DWORD rva;
        DWORD skipRva;
        DWORD resumeRva;
        BYTE patchLen;
        BYTE nodeModRm;
        BYTE bulletModRm;
        bool npcSelfBranch;
        BYTE expected[18];
    };

    static constexpr int kSiteCount = 7;
    static constexpr SiteSpec kSites[kSiteCount] = {
        // 0: Projectile collision (ebp=node, ebx=bullet, je 0x64D92, resume 0x64977)
        {0x64965, 0x64D92, 0x64977, 18, 0x85, 0x83, false,
         {0x8B,0x85,0x9C,0x18,0x00,0x00, 0x3B,0x83,0xB8,0x00,0x00,0x00, 0x0F,0x84,0x1B,0x04,0x00,0x00}},
        // 1: Melee / cone collision (edi=node, esi=bullet, je 0x6559A, resume 0x65561)
        {0x65553, 0x6559A, 0x65561, 14, 0x87, 0x86, false,
         {0x8B,0x87,0x9C,0x18,0x00,0x00, 0x3B,0x86,0xB8,0x00,0x00,0x00, 0x74,0x39}},
        // 2: Flamethrower collision (edi=node, esi=bullet, je 0x66F9A, resume 0x66F61)
        {0x66F53, 0x66F9A, 0x66F61, 14, 0x87, 0x86, false,
         {0x8B,0x87,0x9C,0x18,0x00,0x00, 0x3B,0x86,0xB8,0x00,0x00,0x00, 0x74,0x39}},
        // 3: Sniper / beam collision (ebx=node, ebp=bullet, je 0x68DA8, resume 0x68A2A)
        {0x68A18, 0x68DA8, 0x68A2A, 18, 0x83, 0x85, false,
         {0x8B,0x83,0x9C,0x18,0x00,0x00, 0x3B,0x85,0xB8,0x00,0x00,0x00, 0x0F,0x84,0x7E,0x03,0x00,0x00}},
        // 4: Rifle / SMG / pistol / shotgun CBulletNode (ebx=node, ebp=bullet, je 0x69953, resume 0x695B3)
        {0x695A1, 0x69953, 0x695B3, 18, 0x83, 0x85, false,
         {0x8B,0x83,0x9C,0x18,0x00,0x00, 0x3B,0x85,0xB8,0x00,0x00,0x00, 0x0F,0x84,0xA0,0x03,0x00,0x00}},
        // 5: Grenade / explosion collision (esi=node, ebp=bullet, je 0x6CD2C, resume 0x6CCF4)
        {0x6CCE6, 0x6CD2C, 0x6CCF4, 14, 0x86, 0x85, false,
         {0x8B,0x86,0x9C,0x18,0x00,0x00, 0x3B,0x85,0xB8,0x00,0x00,0x00, 0x74,0x38}},
        // 6: PVE NPC-bullet self-match check (ecx=node, esi=bullet, jne 0x642F6, resume 0x64279)
        {0x6426B, 0x642F6, 0x64279, 14, 0x81, 0x86, true,
         {0x8B,0x81,0x9C,0x18,0x00,0x00, 0x3B,0x86,0xB8,0x00,0x00,0x00, 0x75,0x7D}},
    };

    BYTE* moduleBase = nullptr;
    BYTE* stubPage = nullptr;
    bool installed = false;

    static void emitU32(BYTE*& p, DWORD v) {
        memcpy(p, &v, 4);
        p += 4;
    }

    static void emitRel32(BYTE*& p, BYTE* target) {
        DWORD rel = (DWORD)(target - (p + 4));
        emitU32(p, rel);
    }

    static bool writeCodeBytes(BYTE* addr, const BYTE* bytes, size_t len) {
        DWORD oldProtect = 0;
        if (!VirtualProtect(addr, len, PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
        memcpy(addr, bytes, len);
        DWORD ignored = 0;
        VirtualProtect(addr, len, oldProtect, &ignored);
        FlushInstructionCache(GetCurrentProcess(), addr, len);
        return true;
    }

public:
    bool active() const { return installed; }

    bool install(BYTE* base, FILE* log = nullptr) {
        if (installed) return true;
        if (!base) return false;

        // Verify every site's exact retail bytes before touching any code.
        for (int i = 0; i < kSiteCount; ++i) {
            if (memcmp(base + kSites[i].rva, kSites[i].expected, kSites[i].patchLen) != 0) {
                if (log) {
                    fprintf(log, "PVE hit self-filter verification failed at site=%d rva=0x%lX\n",
                        i, (unsigned long)kSites[i].rva);
                    fflush(log);
                }
                return false;
            }
        }

        BYTE* page = (BYTE*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!page) return false;

        BYTE* stubs[kSiteCount] = {};
        BYTE* cursor = page;
        for (int i = 0; i < kSiteCount; ++i) {
            const auto& s = kSites[i];
            stubs[i] = cursor;
            BYTE* skipTarget = base + s.skipRva;
            BYTE* resumeTarget = base + s.resumeRva;

            // mov eax, [node + 0x189C]
            *cursor++ = 0x8B;
            *cursor++ = s.nodeModRm;
            emitU32(cursor, 0x189Cu);

            // cmp eax, [bullet + 0xB8]
            *cursor++ = 0x3B;
            *cursor++ = s.bulletModRm;
            emitU32(cursor, 0xB8u);

            if (!s.npcSelfBranch) {
                // jne resumeTarget (IDs differ -> definitely not self -> run hit test)
                *cursor++ = 0x0F;
                *cursor++ = 0x85;
                emitRel32(cursor, resumeTarget);

                // mov eax, [node + 0x18A0]
                *cursor++ = 0x8B;
                *cursor++ = s.nodeModRm;
                emitU32(cursor, 0x18A0u);

                // cmp eax, [bullet + 0xBC]
                *cursor++ = 0x3B;
                *cursor++ = s.bulletModRm;
                emitU32(cursor, 0xBCu);

                // je skipTarget (both ID and seat/NPC-tag match -> true self-hit -> skip)
                *cursor++ = 0x0F;
                *cursor++ = 0x84;
                emitRel32(cursor, skipTarget);

                // jmp resumeTarget
                *cursor++ = 0xE9;
                emitRel32(cursor, resumeTarget);
            } else {
                // Site 6 (0x6426B): NPC-bullet branch only matches self-NPC when
                // BOTH [ecx + 0x189C] == [esi + 0xB8] AND [ecx + 0x18A0] == 0x32.
                // jne skipTarget (0x642F6)
                *cursor++ = 0x0F;
                *cursor++ = 0x85;
                emitRel32(cursor, skipTarget);

                // cmp dword ptr [ecx + 0x18A0], 0x32
                *cursor++ = 0x83;
                *cursor++ = 0xB9;
                emitU32(cursor, 0x18A0u);
                *cursor++ = 0x32;

                // jne skipTarget (0x642F6)
                *cursor++ = 0x0F;
                *cursor++ = 0x85;
                emitRel32(cursor, skipTarget);

                // jmp resumeTarget (0x64279)
                *cursor++ = 0xE9;
                emitRel32(cursor, resumeTarget);
            }
        }
        FlushInstructionCache(GetCurrentProcess(), page, (SIZE_T)(cursor - page));

        int patched = 0;
        for (; patched < kSiteCount; ++patched) {
            const auto& s = kSites[patched];
            BYTE patch[18];
            memset(patch, 0x90, sizeof(patch));
            patch[0] = 0xE9;
            DWORD rel = (DWORD)(stubs[patched] - (base + s.rva + 5));
            memcpy(patch + 1, &rel, 4);
            if (!writeCodeBytes(base + s.rva, patch, s.patchLen)) break;
        }

        if (patched != kSiteCount) {
            for (int i = 0; i < patched; ++i) {
                writeCodeBytes(base + kSites[i].rva, kSites[i].expected, kSites[i].patchLen);
            }
            VirtualFree(page, 0, MEM_RELEASE);
            return false;
        }

        moduleBase = base;
        stubPage = page;
        installed = true;
        if (log) {
            fprintf(log, "PVE hit self-filter repair installed sites=%d (roleId+seat/npcTag checked)\n", kSiteCount);
            fflush(log);
        }
        return true;
    }

    void restore() {
        if (!installed) return;
        for (int i = 0; i < kSiteCount; ++i) {
            writeCodeBytes(moduleBase + kSites[i].rva, kSites[i].expected, kSites[i].patchLen);
        }
        if (stubPage) {
            VirtualFree(stubPage, 0, MEM_RELEASE);
            stubPage = nullptr;
        }
        moduleBase = nullptr;
        installed = false;
    }

    ~PveHitSelfFilterFix() { restore(); }

    // Pure predicate mirroring the patched x86 trampoline logic for isolated unit tests.
    static bool shouldSkipSelfHit(DWORD nodeRoleId, DWORD nodeActorTag, DWORD bulletRoleId, DWORD bulletActorTag) {
        return nodeRoleId == bulletRoleId && nodeActorTag == bulletActorTag;
    }
};

} // namespace reborn
