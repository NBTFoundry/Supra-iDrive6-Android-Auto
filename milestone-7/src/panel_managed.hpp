// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S11.
#ifndef PANEL_MANAGED_HPP
#define PANEL_MANAGED_HPP

// The panel composed by NBT Manager instead of the daemon's own LayerManagerControl calls: capabilities `hold` and
// `panel` (bridge 1.17). NBT_PANEL=1282,1281,1283 names the LayerManager surfaces this daemon's windows already use
// (the picture, NBT_AA_SURFACE; the volume pill; the favourites strip), granted to it; the manager puts them on layer
// 0x80000000 as the daemon's focus-hold requests say (hold: pill over picture, 256 hidden; peek: strip over both,
// 256 behind; release: 256 alone). Built with NBT_MANAGED_PANEL, the daemon then sets only its Screen windows' own
// properties: no render order, regions or visibility of the picture, the pill or 256. The favourites strip keeps its
// own visibility and capture. Without the variable (an older manager): everything as before.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {

// "<picture>,<overlay>,<bar>" exactly, each a plain decimal.
inline bool panelValueIs(const char* value, int picture, int overlay, int bar) {
    char want[48];
    snprintf(want, sizeof(want), "%d,%d,%d", picture, overlay, bar);
    return value && strcmp(value, want) == 0;
}

// Whether NBT Manager composes this daemon's surfaces: NBT_PANEL names them, and the picture is on 1282 (the
// default NBT_AA_SURFACE; never 1280, CarPlay's). Read once.
// With NBT_MANAGER_ONLY (nbt_manager_only.hpp) always (the picture forced to 1282): without the grant nothing places
// the surfaces.
#ifdef NBT_MANAGER_ONLY
// A constant, so that the paths after `if (panelManaged()) return;` are left out of the build. Whether the manager gave
// the surfaces is said once at the start (nbt_manager_only.hpp).
inline bool panelManaged() { return true; }
#else
inline bool panelManaged() {
    static int managed = -1;
    if (managed < 0) {
        const char* panel = getenv("NBT_PANEL");
        const char* surface = getenv("NBT_AA_SURFACE");
        const bool ours = panelValueIs(panel, 1282, 1281, 1283) && (!surface || !*surface || !strcmp(surface, "1282"));
        if (panel)
            printf(ours ? "[Panel] NBT Manager composes surfaces %s (NBT_PANEL): no LayerManagerControl for them\n"
                        : "[Panel] NBT_PANEL=%s does not name this daemon's surfaces: it places them itself\n",
                   panel);
        managed = ours ? 1 : 0;
    }
    return managed == 1;
}
#endif

// What the daemon would read or set of LayerManager itself beyond its own surfaces (the CarPlay check of surface
// 1280, the NBT_DIAG dump, CarPlay's shared surface): never while NBT Manager composes the panel.
#ifdef NBT_MANAGED_PANEL
#define NBT_LM_DIRECT (!nbt::panelManaged())
#else
#define NBT_LM_DIRECT true
#endif

}  // namespace nbt

#endif  // PANEL_MANAGED_HPP
