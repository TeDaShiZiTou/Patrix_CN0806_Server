#pragma once
#ifdef REBORN_MOVEMENT_QA
// Input-only movement regression. Compiled solely into the isolated QA host.
// Position/health/game-clock writes and global input are deliberately absent.
namespace reborn {
class MovementQa {
    inline static MovementQa* active = nullptr;
    BYTE* devices[2] = {};
    void** tables[2] = {};
    void** clones[2] = {};
    LARGE_INTEGER frequency = {}, started = {};
    FILE* samples = nullptr;
    unsigned polls = 0;
    double elapsed() const {
        LARGE_INTEGER now = {}; QueryPerformanceCounter(&now);
        return (double)(now.QuadPart - started.QuadPart) / frequency.QuadPart;
    }
    static HRESULT WINAPI deviceState(void* device, DWORD size, void* data) {
        if (!data) return E_POINTER;
        memset(data, 0, size);
        if (active && device == active->devices[1] && size >= 256) {
            ++active->polls;
            const double t = active->elapsed();
            if (t >= 0.8 && t < 2.6) ((BYTE*)data)[0x11] = 0x80;
        }
        return S_OK;
    }
public:
    bool install(BYTE* system) {
        QueryPerformanceFrequency(&frequency); QueryPerformanceCounter(&started);
        BYTE* input = *(BYTE**)(system + 28);
        for (int i = 0; i < 2; ++i) {
            BYTE* object = input ? *(BYTE**)(input + (i ? 64 : 68)) : nullptr;
            devices[i] = object ? *(BYTE**)(object + (i ? 32 : 60)) : nullptr;
            if (!devices[i]) { restore(); return false; }
            tables[i] = *(void***)devices[i];
            clones[i] = (void**)VirtualAlloc(nullptr, 32 * sizeof(void*), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!clones[i]) { restore(); return false; }
            memcpy(clones[i], tables[i], 32 * sizeof(void*));
            clones[i][9] = (void*)deviceState;
            *(void***)devices[i] = clones[i];
        }
        samples = fopen("offline_dev/analysis/movement-qa.csv", "w");
        if (!samples) { restore(); return false; }
        fprintf(samples, "qpc,frame,seat,visible_x,visible_y,visible_z,authority_x,authority_y,authority_z,hp,life,input_polls,dt_us,encoded_x,encoded_z,relative_x,relative_z,collision_mode\n");
        active = this;
        return true;
    }
    bool sample(BYTE* visible, BYTE* authority, DWORD mask, unsigned long frame, ULONGLONG dtUs) {
        LARGE_INTEGER now = {}; QueryPerformanceCounter(&now);
        for (int seat = 0; seat < 16; ++seat) {
            if (!(mask & (1u << seat))) continue;
            float pos[2][3] = {},encoded[3]={},relative[3]={}; int hp = -1, life = -1, collisionMode=-1;
            BYTE* managers[2] = {visible, authority};
            bool ok = true;
            for (int side = 0; side < 2; ++side) {
                BYTE* player = managers[side] ? *(BYTE**)(managers[side] + 28 + seat * 4) : nullptr;
                BYTE* unit = player ? *(BYTE**)(player + 172) : nullptr;
                BYTE* node = unit ? *(BYTE**)(unit + 4) : nullptr;
                if (!node) { ok = false; break; }
                float scratch[3] = {};
                float* p = ((float* (__thiscall*)(void*, void*))(*(void***)node)[116 / 4])(node, scratch);
                memcpy(pos[side], p, 12);
                if(!side){
                    BYTE* value=*(BYTE**)(unit+0x2C);
                    for(int i=0;i<12;++i)((BYTE*)encoded)[i]=~value[i];
                    memcpy(relative,node+0x58,12);collisionMode=*(BYTE*)(unit+0x230);
                }
                if (side) { hp = ~**(int**)(unit + 132); life = *(int*)(unit + 128); }
            }
            if (ok) fprintf(samples, "%lld,%lu,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%d,%u,%llu,%.6f,%.6f,%.6f,%.6f,%d\n",
                now.QuadPart, frame, seat, pos[0][0], pos[0][1], pos[0][2], pos[1][0], pos[1][1], pos[1][2], hp, life, polls, dtUs,encoded[0],encoded[2],relative[0],relative[2],collisionMode);
        }
        return elapsed() >= 9.0;
    }
    void restore() {
        if (active == this) active = nullptr;
        for (int i = 0; i < 2; ++i) {
            if (devices[i] && tables[i]) *(void***)devices[i] = tables[i];
            if (clones[i]) VirtualFree(clones[i], 0, MEM_RELEASE);
            devices[i] = nullptr; tables[i] = nullptr; clones[i] = nullptr;
        }
        if (samples) fclose(samples);
        samples = nullptr;
    }
    ~MovementQa() { restore(); }
};
}
#endif
