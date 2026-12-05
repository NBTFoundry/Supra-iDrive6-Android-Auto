// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S21.
//
// NBT_CAR_PROFILE_SDK: the vehicle and panel profile (car_config.hpp) without the daemon's own reads of the car:
// carplay.ini through the NBT App SDK's read_car_profile(), the panel size from QNX Screen's display 0 (the API the
// daemon draws its windows with) instead of `LayerManagerControl get screen 0`. The rules that turn them into a make
// and a screen size are NBT-AAD's, unchanged.
#ifndef NBT_CAR_PROFILE_SDK_HPP
#define NBT_CAR_PROFILE_SDK_HPP

namespace nbt {

struct CarConfig;

// carplay.ini's facts into `c` (iniPath, coded, manufacturer, model, oemIcon) and its first [Screen] size into
// `w`, `h`: `forced` (NBT_CARPLAY_INI) first, then the car's. Always true: no other reader follows.
bool carProfileFromSdk(const char* forced, CarConfig& c, int& w, int& h);
// The central display's size, 0x0 when Screen gives none.
void carProfileDisplaySize(int& w, int& h);

}  // namespace nbt

#endif
