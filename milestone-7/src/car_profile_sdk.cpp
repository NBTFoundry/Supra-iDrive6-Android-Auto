// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S21 (car_profile_sdk.hpp).
#include "car_profile_sdk.hpp"

#include "car_config.hpp"
#include "nbt/app/car_profile.hpp"

#ifdef __QNX__
#include "screen_video.h"

extern "C" int screen_get_display_property_iv(screen_display_t display, int property, int* value);
#endif

namespace nbt {

bool carProfileFromSdk(const char* forced, CarConfig& c, int& w, int& h) {
    app::CarProfile p;
    const bool found = (forced && *forced && app::read_car_profile(&p, forced)) || app::read_car_profile(&p);
    w = h = 0;
    if (!found) return true;
    c.iniPath = p.path;
    c.coded = p.coding;
    c.manufacturer = p.manufacturer;
    c.model = p.model;
    c.oemIcon = p.logo;
    w = p.width;
    h = p.height;
    return true;
}

void carProfileDisplaySize(int& w, int& h) {
    w = h = 0;
#ifdef __QNX__
    const int kPropertySize = 40;   // SCREEN_PROPERTY_SIZE
    screen_context_t ctx = NULL;
    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0) return;
    int count = 0;
    if (screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &count) == 0 && count > 0 && count <= 8) {
        screen_display_t displays[8];
        int size[2] = {0, 0};
        if (screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void**)displays) == 0 &&
            screen_get_display_property_iv(displays[0], kPropertySize, size) == 0) {
            w = size[0];
            h = size[1];
        }
    }
    screen_destroy_context(ctx);
#endif
}

}  // namespace nbt
