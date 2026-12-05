#pragma once

namespace reborn { namespace room {
// Keep the eight retail indices stable; the ninth entry is the explicit solo option.
inline int playersForIndex(int index) {
    return index == 8 ? 1 : (index >= 0 && index < 8 ? (index + 1) * 2 : 2);
}
inline int indexForPlayers(int players) {
    return players <= 1 ? 8 : (players > 16 ? 7 : players / 2 - 1);
}
}}
