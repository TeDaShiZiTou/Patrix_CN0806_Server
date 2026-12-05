#pragma once

namespace reborn {
// Retail CheckDeadTime (303C0) delays the knife pose for five seconds.
// SetAction also defers both model tracks while the 50 ms hit pose is active.
// Use the retail transitions and hit-pose completion so a dead player cannot
// retain the living pose; collision, particles and respawn stay engine-owned.
class NativePvpDeathFix {
    BYTE* core_ = nullptr;
    DWORD handled_ = 0;
    unsigned transitions_ = 0;
    unsigned poseInterruptions_ = 0;
public:
    bool install(BYTE* core) {
        const BYTE expected[] = {0x83,0xec,0x0c,0x56,0x8b,0xf1,0x83,0xbe,0x80,0,0,0,2};
        const BYTE hitPose[] = {0xd9,0xee,0x56,0x8b,0xf1,0xd8,0x96,0x7c,1,0,0};
        if(!core || memcmp(core+0x303c0,expected,sizeof(expected)) ||
           memcmp(core+0x2f1c0,hitPose,sizeof(hitPose)) ||
           *(float*)(core+0x135c48)!=5.0f || *(float*)(core+0x1355e8)!=0.05f)return false;
        core_=core;return true;
    }
    void update(BYTE* manager) {
        if(!core_ || !manager || manager[0x259])return;
        const int mode=*(int*)(manager+0x168);
        if(mode!=0 && mode!=4 && mode!=5)return;
        for(int seat=0;seat<16;++seat) {
            const DWORD bit=1u<<seat;
            BYTE* player=*(BYTE**)(manager+28+seat*4);
            BYTE* unit=player?*(BYTE**)(player+172):nullptr;
            if(!unit || *(int*)(unit+128)!=2) { handled_&=~bit;continue; }
            const bool first=(handled_&bit)==0;
            handled_|=bit;
            int action=*(int*)(unit+0x124);
            if(first && *(int*)(unit+0x148)==4 && action!=4 && action!=5 && action!=6) {
                // This is the pose threshold, not the respawn clock at player+0xB4.
                *(float*)(unit+0x168)=*(float*)(core_+0x135c48);
                ((void (__thiscall*)(void*,float))(core_+0x303c0))(unit,0.01f);
                action=*(int*)(unit+0x124);
                if(action==5)++transitions_;
            }
            const float hitPose=*(float*)(unit+0x17c);
            if((action==4 || action==5 || action==6) && hitPose>0.0f) {
                // SetAction has already selected death logically. Finish the
                // native temporary override to apply BOTH model tracks now.
                ((void (__thiscall*)(void*,float))(core_+0x2f1c0))(unit,hitPose+0.01f);
                if(*(float*)(unit+0x17c)==0.0f)++poseInterruptions_;
            }
        }
    }
    unsigned transitions() const { return transitions_; }
    unsigned poseInterruptions() const { return poseInterruptions_; }
};
}
