// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S25.
//
// NBT_WIFI_RETRY: the wireless start keeps up with a phone that starts over. The phone sets the pace of its tries (a
// new Bluetooth link every second or two); the car can only answer each one at once and change nothing between them:
//  - After the phone accepted the Wi-Fi start and closed Bluetooth, the wait for its TCP connection (up to
//    NBT_WIFI_JOIN_WAIT_S, 20 s) ends as soon as the phone asks for the Android Auto Bluetooth link again: it gave
//    that try up. The TCP listener still takes a connection that comes later: a wait ended so is not a "did not
//    connect" for the listener's recovery (no re-created listener under a phone that is joining the Wi-Fi).
//  - The handshake variant (wireless_setup.hpp: legacy, version-first, proactive) after which a phone last connected
//    is tried first, remembered in <data dir>/wpp-mode; NBT-AAD's order follows on failures. NBT_WPP_MODE still pins.
//  - A failed handshake does not re-register the Bluetooth service while the phone is asking (its next try would meet
//    a service being removed), with two exceptions:
//     . the phone started the wireless setup itself on that link (its own WifiStartRequest: Android Auto's
//       phone-initiated start, which a phone that was projecting when the link went away uses) and did not go on to
//       ask for the Wi-Fi details: it keeps that start of its own, link after link, until the service is registered
//       again; then it takes the car's start (nf-android-auto issue 2, an F36: one session, then every reconnect
//       failed so; NBT-AAD's own rule, a re-registration after every failed handshake, reconnected in about 30 s);
//     . the hold has lasted kSppHoldCapSec (60 s) over failed handshakes: the idle loop's cap, which never runs when
//       the phone opens its next link within the 2 s after a failure.
//    NBT_SPP_REREG_HOLD_S=0: no hold, re-registered at once as before.
// Without NBT_WIFI_RETRY, NBT-AAD's own behaviour. Host-tested in nf-android-auto (tests/wifi_retry_test.cpp,
// tests/wifi_reconnect_test.cpp).
#ifndef NBT_WIFI_RETRY_HPP
#define NBT_WIFI_RETRY_HPP
#ifdef NBT_WIFI_RETRY

#include <stdint.h>

namespace nbt {
namespace wifiretry {

// Bluetooth thread: the phone asked for the Android Auto serial link (a GAP ServiceRequest for 'SPP').
void asked();
// Pure: the variant of try `fails` (0 = the first), `order` NBT-AAD's rotation, `learned` the variant after which a
// phone last connected (-1: none): `learned` first, then `order` without it.
int pickMode(const int order[3], int fails, int learned);
// Wireless thread, once per try (a new link): the variant of this try, with what <data dir>/wpp-mode holds (read
// once). What the phone did on the last link is forgotten here.
int mode(const int order[3], int fails);
// wireless_setup.cpp, on the link of this try: the phone sent its own WifiStartRequest; it asked for the Wi-Fi details.
void phoneStarted();
void infoAsked();
// The phone accepted the Wi-Fi start: a request for the Bluetooth link from now on ends the wait.
void accepted();
// While waiting for the phone's TCP connection: false once the phone asked for the Bluetooth link again.
bool waiting();
// After that wait: true when it ran its whole length (the phone did not come back meanwhile).
bool waitedOut();
// After the wait, `connected` when the phone's session came up: the variant is remembered then.
void result(int mode, bool connected);

// Outcome of settling a deferred join check (when the phone's SPP request ended waiting() early).
struct PendingJoin {
    bool active;       // accepted try whose joinWait ended early on an SPP ServiceRequest
    int mode;          // handshake variant of that try
    uint32_t closedAt; // monotonic seconds when Bluetooth closed (0 stored as 1)
};
enum PendingOutcome {
    kPendingNone = 0,
    kPendingTimedOut = 1,   // joinWait elapsed with no TCP session -> count failure + recoverWifiPath
    kPendingSuperseded = 2, // newer Android Auto WPP link spoke with no TCP session -> count failure
};
// Pure rule for deferred join settlement.
PendingOutcome settlePendingRule(PendingJoin* pending, bool spokeWpp, uint32_t now, int joinWaitSec);

// TCP session connected (kTransportTcp): remembers any deferred handshake variant and cancels pending timeout.
void connected();
// Consumes and clears the one-shot TCP-connected flag so wirelessThread can reset apNoJoin.
bool consumeConnected();
// Called after joinWait ends early without a session: returns true if TCP already connected since accepted();
// otherwise records the try as pending and returns false so no failure is counted yet.
bool defer(int mode);
// Checks whether a pending deferred try timed out or was superseded by a new WPP link.
PendingOutcome takeSettled(int joinWaitSec, bool spokeWpp);
// Clears any pending deferred try (for example, USB handoff).
void cancelPending();

// Why a failed handshake re-registers the Bluetooth service, or not.
enum Bounce {
    kBounceFree,          // the phone is not asking: re-registered (NBT-AAD's own rule)
    kBounceHeld,          // it is asking: left registered
    kBounceCapped,        // ... for kSppHoldCapSec already: re-registered anyway
    kBouncePhoneStarted,  // it started the setup itself and did not take the car's answer: re-registered
};
// Pure: the rule. `phoneStartedOnly`: the phone sent its own WifiStartRequest on the failed link and did not ask for
// the Wi-Fi details after it; `asking`: sppPhoneAsking(); `*heldSince`: when this hold over failed handshakes began
// (0: none), updated; `now`, `capSec`: monotonic seconds, the cap (kSppHoldCapSec).
Bounce bounceRule(bool phoneStartedOnly, bool asking, uint32_t* heldSince, uint32_t now, int capSec);
// After a failed handshake: whether to re-register the Bluetooth service now (bounceRule with this link's facts).
bool bounce();

}  // namespace wifiretry
}  // namespace nbt

#define NBT_WIFI_RETRY_ASKED(yes) \
    do { \
        if (yes) nbt::wifiretry::asked(); \
    } while (0)
#define NBT_WIFI_RETRY_MODE(order, fails) nbt::wifiretry::mode(order, fails)
#define NBT_WIFI_RETRY_PHONE_START() nbt::wifiretry::phoneStarted()
#define NBT_WIFI_RETRY_INFO_ASKED() nbt::wifiretry::infoAsked()
#define NBT_WIFI_RETRY_ACCEPTED() nbt::wifiretry::accepted()
#define NBT_WIFI_RETRY_WAITING() nbt::wifiretry::waiting()
#define NBT_WIFI_RETRY_WAITED_OUT() nbt::wifiretry::waitedOut()
#define NBT_WIFI_RETRY_RESULT(mode, connected) nbt::wifiretry::result(mode, connected)
#define NBT_WIFI_RETRY_CONNECTED() nbt::wifiretry::connected()
#define NBT_WIFI_RETRY_CONSUME_CONNECTED() nbt::wifiretry::consumeConnected()
#define NBT_WIFI_RETRY_DEFER(mode) nbt::wifiretry::defer(mode)
#define NBT_WIFI_RETRY_TAKE_SETTLED(joinWait, spokeWpp) ((int)nbt::wifiretry::takeSettled(joinWait, spokeWpp))
#define NBT_WIFI_RETRY_CANCEL_PENDING() nbt::wifiretry::cancelPending()
#define NBT_WIFI_RETRY_BOUNCE() nbt::wifiretry::bounce()

#else

#define NBT_WIFI_RETRY_ASKED(yes) \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_MODE(order, fails) (order)[(fails) % 3]
#define NBT_WIFI_RETRY_PHONE_START() \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_INFO_ASKED() \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_ACCEPTED() \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_WAITING() true
#define NBT_WIFI_RETRY_WAITED_OUT() true
#define NBT_WIFI_RETRY_RESULT(mode, connected) \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_CONNECTED() \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_CONSUME_CONNECTED() false
#define NBT_WIFI_RETRY_DEFER(mode) false
#define NBT_WIFI_RETRY_TAKE_SETTLED(joinWait, spokeWpp) 0
#define NBT_WIFI_RETRY_CANCEL_PENDING() \
    do { \
    } while (0)
#define NBT_WIFI_RETRY_BOUNCE() true

#endif // NBT_WIFI_RETRY
#endif
