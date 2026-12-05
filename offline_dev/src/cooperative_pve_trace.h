#pragma once
#include <cstdint>

namespace reborn::cooperativetrace {
struct AttackInputState {
    std::uint32_t lastPressEvent;
    std::uint32_t lastPressAt;
    bool down;
};
struct AttackCandidate {
    std::uint32_t event;
    std::uint32_t ageMs;
    bool matched;
};
inline bool attackTransitionNeeded(const AttackInputState& state,bool down) {
    return state.down!=down;
}
inline void observeAttackTransition(AttackInputState& state,bool down,
                                    std::uint32_t event,std::uint32_t now) {
    state.down=down;
    if(down){state.lastPressEvent=event;state.lastPressAt=now;}
}
inline AttackCandidate recentAttackCandidate(const AttackInputState& state,
        bool sameLocalActor,std::uint32_t now,std::uint32_t maximumAgeMs) {
    if(!sameLocalActor||!state.lastPressEvent)return {0,0,false};
    const std::uint32_t age=now-state.lastPressAt;
    if(age>maximumAgeMs)return {0,age,false};
    return {state.lastPressEvent,age,true};
}
}
