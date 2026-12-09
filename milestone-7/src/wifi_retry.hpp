// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S25.
//
// NBT_WIFI_RETRY: the wireless start keeps up with a phone that starts over. The phone sets the pace of its tries (a
// new Bluetooth link every second or two); the car can only answer each one at once and change nothing between them:
//  - After the phone accepted the Wi-Fi start and closed Bluetooth, the wait for its TCP connection (up to
//    NBT_WIFI_JOIN_WAIT_S, 20 s) ends as soon as the phone asks for the Android Auto Bluetooth link again: it gave
//    that try up. The TCP listener still takes a connection that comes later.
//  - The handshake variant (wireless_setup.hpp: legacy, version-first, proactive) after which a phone last connected
//    is tried first, remembered in <data dir>/wpp-mode; NBT-AAD's order follows on failures. NBT_WPP_MODE still pins.
//  - A failed handshake does not re-register the Bluetooth service while the phone is asking (its next try would meet
//    a service being removed): the idle loop's hold decides then, as for every other re-registration
//    (NBT_SPP_REREG_HOLD_S=0: no hold, re-registered at once as before).
// Without NBT_WIFI_RETRY, NBT-AAD's own behaviour. Host-tested in nf-android-auto (tests/wifi_retry_test.cpp).
#ifndef NBT_WIFI_RETRY_HPP
#define NBT_WIFI_RETRY_HPP
#ifdef NBT_WIFI_RETRY

namespace nbt {
namespace wifiretry {

// Bluetooth thread: the phone asked for the Android Auto serial link (a GAP ServiceRequest for 'SPP').
void asked();
// Pure: the variant of try `fails` (0 = the first), `order` NBT-AAD's rotation, `learned` the variant after which a
// phone last connected (-1: none): `learned` first, then `order` without it.
int pickMode(const int order[3], int fails, int learned);
// Wireless thread: the variant of this try, with what <data dir>/wpp-mode holds (read once).
int mode(const int order[3], int fails);
// The phone accepted the Wi-Fi start: a request for the Bluetooth link from now on ends the wait.
void accepted();
// While waiting for the phone's TCP connection: false once the phone asked for the Bluetooth link again.
bool waiting();
// After the wait, `connected` when the phone's session came up: the variant is remembered then.
void result(int mode, bool connected);
// After a failed handshake: whether to re-register the Bluetooth service now (not while the phone is asking).
bool bounce();

}  // namespace wifiretry
}  // namespace nbt

#define NBT_WIFI_RETRY_ASKED(yes) \
    do { \
        if (yes) nbt::wifiretry::asked(); \
    } while (0)
#define NBT_WIFI_RETRY_MODE(order, fails) nbt::wifiretry::mode(order, fails)
#define NBT_WIFI_RETRY_ACCEPTED() nbt::wifiretry::accepted()
#define NBT_WIFI_RETRY_WAITING() nbt::wifiretry::waiting()
#define NBT_WIFI_RETRY_RESULT(mode, connected) nbt::wifiretry::result(mode, connected)
#define NBT_WIFI_RETRY_BOUNCE() nbt::wifiretry::bounce()

#else

#define NBT_WIFI_RETRY_ASKED(yes) \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_MODE(order, fails) (order)[(fails) % 3]
#define NBT_WIFI_RETRY_ACCEPTED() \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_WAITING() true
#define NBT_WIFI_RETRY_RESULT(mode, connected) \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_BOUNCE() true

#endif // NBT_WIFI_RETRY
#endif
