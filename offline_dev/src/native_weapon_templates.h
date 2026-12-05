#pragma once
struct NativeWeaponTemplateAlias { unsigned long item,source; };
inline constexpr NativeWeaponTemplateAlias nativeWeaponTemplateAliases[]={
    {220236000,220146000},
    {220246300,220156300},
};
inline constexpr unsigned long nativeWeaponTemplateItem(unsigned long item) {
    // These shipped G1 IDs reuse the original weapon parameter file but have
    // no separate entry in the native node-template converter.
    for(const auto& alias:nativeWeaponTemplateAliases)if(alias.item==item)return alias.source;
    return item;
}
