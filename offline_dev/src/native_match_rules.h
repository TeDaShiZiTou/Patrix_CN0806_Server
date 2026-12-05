#pragma once
#include "offline_frontend.h"

namespace reborn {
inline bool applyRoomDuration(const Profile& profile,void* clientManager,void* authorityManager) {
    // Game.exe NewRoom.ui: 0=10 min, 1=15 min, 2=20 min. The core's
    // CGameManagerBase +400 is the limit in seconds; +404 is elapsed time.
    // PvE and training use their native wave/stage completion rules.
    if(profile.mode<0 || profile.mode>5 || profile.mode==3 || (!clientManager && !authorityManager))return false;
    int condition=profile.overCondition>=0 && profile.overCondition<=2?profile.overCondition:0;
    float seconds=600.0f+300.0f*condition;
    if(clientManager)*(float*)((BYTE*)clientManager+400)=seconds;
    if(authorityManager)*(float*)((BYTE*)authorityManager+400)=seconds;
    return true;
}
}
