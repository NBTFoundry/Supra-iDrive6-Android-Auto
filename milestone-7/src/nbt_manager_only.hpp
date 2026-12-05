// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S17.
//
// NBT_MANAGER_ONLY: the daemon reaches the car only through NBT Manager and the NBT App SDK. Each seam's managed path
// is then its only one: a channel the manager did not grant leaves that part of the daemon off (said once in the
// log), never NBT-AAD's own way to the car. With it the build links none of the car's libraries for those parts
// (libusbdi, liba2i_client) and loads none at run time (DSI, mm-renderer).
//
//   S6  MOST           no MOST without NBT_MOST_FD
//   S7  video          the SDK's decoder always (NBT_VIDEO_DECODER=aad ignored)
//   S9  voice prompts  no prompts without NBT Manager's mixer
//   S10 microphone     no microphone without NBT_MIC_FD
//   S11 panel          never LayerManagerControl: NBT Manager composes the panel (S21: the panel size from Screen)
//   S12 SOME/IP        no connection but the KOMBI's, through the manager
//   S15 DSI            DSI clients through the manager only
//   S16 USB            phones on USB through the manager only
//   S24 favourites     the strip only from the manager's copies of iDrive's bar (capture): none without NBT_CAPTURE_FD
//   audio/a2i_off.cpp  replaces audio/a2i_stream.cpp: no A2I endpoint of the daemon's own
//   managerOnlyEnv()   the firewall is the manager's (capability `net`): never 'pfctl -d' or rules of the daemon's
//                      own (NBT_PF_ALLOWED: neither is built, nor the --pf-* commands); touches only from the
//                      manager's relay (NBT_TOUCH_PORT), never the car's port
#ifndef NBT_MANAGER_ONLY_HPP
#define NBT_MANAGER_ONLY_HPP

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NBT_MANAGER_ONLY
#define NBT_PF_ALLOWED false
#else
#define NBT_PF_ALLOWED true
#endif

namespace nbt {

// Says once per part that the manager did not grant it (no fallback follows).
inline void managerOnlyOff(bool* said, const char* part, const char* what) {
    if (*said) return;
    *said = true;
    printf("[%s] NBT Manager did not grant %s: off (this build has no other way to the car)\n", part, what);
}

// Run once at the start of main(), before anything reads these: NBT-AAD's own ways to the car's firewall and touch
// port are switched off whatever the environment says.
inline void managerOnlyEnv() {
    setenv("NBT_KEEP_PF", "1", 1);   // the manager opened the daemon's port for this run
    setenv("NBT_PF_AUTO", "0", 1);   // and no rules are written into the car's pf.conf
    setenv("NBT_AA_SURFACE", "1282", 1);   // the picture on its own surface, never CarPlay's 1280 (seam S11)
    unsetenv("NBT_TOUCH_PROBE");
    setenv("NBT_TOUCH_CONNECT", "0", 1);
    const char* port = getenv("NBT_TOUCH_PORT");
    if (!port || !*port) {
        bool said = false;
        setenv("NBT_TOUCH_FWD", "0", 1);
        managerOnlyOff(&said, "Main", "touch");
    }
    const char* panel = getenv("NBT_PANEL");
    if (!panel || strcmp(panel, "1282,1281,1283") != 0) {
        bool said = false;
        managerOnlyOff(&said, "Panel", "this daemon's surfaces (NBT_PANEL): nothing places them");
    }
    printf("[Main] NBT Manager only: firewall, touch and the car's services through the manager\n");
}

}  // namespace nbt

#endif  // NBT_MANAGER_ONLY_HPP
