// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S8.
#ifndef CAR_CONTROLLER_FEED_HPP
#define CAR_CONTROLLER_FEED_HPP

// The iDrive controller as NBT Manager decodes it, instead of its raw MOST messages (FBlock 0xE5): capability
// `controller` with `hold` (bridge 1.15), one state per change on NBT_CONTROLLER_FD while iDrive is held for Android
// Auto, read with the NBT App SDK's nbt::controller::Input. Built with NBT_CONTROLLER_FEED (and this file's .cpp);
// used when the variable names an open descriptor and the MOST client runs over NBT Manager's socket (seam S6),
// whose thread reads it (most::Bridge::addSource): the events reach CcsInput's and InputActivity's callbacks on the
// thread their MOST messages did. Those two call in at attach() (car/ccs_input.cpp, car/input_activity.cpp) and
// leave out their E5 routes and device controls when it is used; otherwise the raw messages as before.
//
// The events are CcsDecoder's: the same keycodes (NBT_KEY_<SLOT>), rotary direction (NBT_KNOB_INVERT), one tilt at a
// time (a diagonal is the direction before it clockwise, as on the 12-step clock), and the releases made up when the
// manager goes quiet (iDrive took the screen, the link went down) have `cancel` set. The steering wheel stays on MOST.

#include <stdint.h>

#include "car/ccs_config.hpp"
#include "car/ccs_decoder.hpp"
#include "nbt/controller/input.hpp"

namespace nbt {
namespace car {

// One change of the manager's state as CcsDecoder's events (pure; host-tested: nf-android-auto
// tests/controller_feed_test.cpp).
class FeedDecoder {
public:
    // Enough for any one change: the rotation, a tilt let go and another taken, the push, every hard key.
    enum { kMaxEvents = 1 + 2 + 2 + 2 * CCS_SLOTS };

    FeedDecoder();
    void configure(const CcsConfig& cfg);
    // `keys`: NBT_CONTROLLER_* held now (the reader's state), `connected`: false when the manager went quiet; `e`:
    // what changed. Returns the number of events written to out (at most max).
    int feed(uint32_t keys, bool connected, const controller::Event& e, CcsEvent* out, int max);
    // The DPAD key for the tilts held (0: none).
    static uint32_t tiltKey(uint32_t keys);

private:
    CcsDecoder keys_;   // the slot keys, as configured
    bool invert_;
    uint32_t tilt_;     // the DPAD key held
};

class ControllerFeed {
public:
    typedef void (*KeysCb)(const CcsEvent& ev, void* user);       // CcsInput's (car/ccs_input.hpp)
    typedef void (*ActivityCb)(const char* what, void* user);     // InputActivity's (car/input_activity.hpp)

    // Before the MOST client's start(). True when the feed carries the controller: the caller then adds no E5 route.
    // CcsInput's events: those with a keycode, and every turn.
    static bool attachKeys(const CcsConfig& cfg, KeysCb cb, void* user);
    // InputActivity's reports: a press (mapped or not) or a turn, one per change.
    static bool attachActivity(ActivityCb cb, void* user);
};

} // namespace car
} // namespace nbt

#endif
