#pragma once
// Retail UI.pkg / LevelExp.txt; the final sentinel is not a playable level.
inline int nativeAccountLevel(unsigned long experience) {
    const unsigned long thresholds[]={1,800,3240,5802,8492,11316,14282,17396,20666,24099,27704,31490,35464,39637,44019,48620,53451,58524,63850,69443,75315,81480,87954,94752,101890,109384,117254,125516,134192,143302,152867,162910,173456,184529,196155,208363,221181,234640,248772,263611};
    int level=1;for(int i=1;i<40;++i)if(experience>=thresholds[i])level=i+1;return level;
}
