// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S25 (wifi_retry.hpp).
#include "wifi_retry.hpp"

#ifdef NBT_WIFI_RETRY

#include "bluetooth_manager.hpp"
#include "nbt_paths.hpp"
#include "spp_rereg.hpp"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace nbt {
namespace wifiretry {
namespace {

const char kModeFile[] = "wpp-mode";
unsigned g_asks = 0;    // the phone's requests for the link (Bluetooth thread; __sync access)
unsigned g_seen = 0;    // ... counted when it accepted the Wi-Fi start (wireless thread)
bool g_told = false;    // this wait's early end logged
bool g_early = false;   // this wait ended because the phone asked again
int g_learned = -2;     // -2 not read yet, -1 none, else the variant (wireless thread)
// This try's link (wireless thread: the handshake and the link's service run there).
bool g_phoneStarted = false;   // the phone sent its own WifiStartRequest
bool g_infoAsked = false;      // ... and asked for the Wi-Fi details after it
uint32_t g_heldSince = 0;      // failed handshakes held since (monotonic s), 0 none

unsigned asks() { return __sync_fetch_and_add(&g_asks, 0u); }

uint32_t monoSec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec;
}

int learned() {
    if (g_learned == -2) {
        g_learned = -1;
        const FilePath path = dataFile(kModeFile);
        FILE* f = fopen(path.c_str(), "r");
        int v = -1;
        if (f) {
            if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 2) g_learned = v;
            fclose(f);
        }
        if (g_learned >= 0)
            printf("[Wireless] handshake variant %d first: the phone last connected after it (%s)\n", g_learned,
                   path.c_str());
    }
    return g_learned;
}

}  // namespace

void asked() { __sync_fetch_and_add(&g_asks, 1u); }

int pickMode(const int order[3], int fails, int learned) {
    if (fails < 0) fails = 0;
    if (learned < 0 || learned > 2) return order[fails % 3];
    int rotation[3] = { learned, -1, -1 };
    int n = 1;
    for (int i = 0; i < 3 && n < 3; ++i) {
        if (order[i] != learned) rotation[n++] = order[i];
    }
    return n == 3 ? rotation[fails % 3] : order[fails % 3];
}

int mode(const int order[3], int fails) {
    g_phoneStarted = false;
    g_infoAsked = false;
    return pickMode(order, fails, learned());
}

void phoneStarted() { g_phoneStarted = true; }

void infoAsked() {
    if (g_phoneStarted) g_infoAsked = true;
}

void accepted() {
    g_seen = asks();
    g_told = false;
    g_early = false;
    g_heldSince = 0;
}

bool waiting() {
    if (asks() == g_seen) return true;
    g_early = true;
    if (!g_told) {
        g_told = true;
        printf("[Wireless] the phone asked for the Android Auto Bluetooth link again: it gave this try up, so its "
               "next one is answered now (a TCP connection that still comes is taken)\n");
    }
    return false;
}

bool waitedOut() { return !g_early; }

void result(int mode, bool connected) {
    if (!connected || mode < 0 || mode > 2 || mode == learned()) return;
    g_learned = mode;
    makeDataDir();
    const FilePath path = dataFile(kModeFile);
    FILE* f = fopen(path.c_str(), "w");
    if (!f) {
        printf("[Wireless] could not save %s: %s\n", path.c_str(), strerror(errno));
        return;
    }
    fprintf(f, "%d\n", mode);
    fclose(f);
    printf("[Wireless] the phone connected after handshake variant %d: it is tried first from now on (%s)\n", mode,
           path.c_str());
}

Bounce bounceRule(bool phoneStartedOnly, bool asking, uint32_t* heldSince, uint32_t now, int capSec) {
    if (phoneStartedOnly) {
        *heldSince = 0;
        return kBouncePhoneStarted;
    }
    if (!asking) {
        *heldSince = 0;
        return kBounceFree;
    }
    if (!*heldSince) {
        *heldSince = now ? now : 1;
        return kBounceHeld;
    }
    if (sppHoldCapDue(*heldSince, now, capSec)) {
        *heldSince = 0;
        return kBounceCapped;
    }
    return kBounceHeld;
}

bool bounce() {
    unsigned ago = 0;
    const bool asking = sppPhoneAsking(&ago);
    const uint32_t since = g_heldSince;
    switch (bounceRule(g_phoneStarted && !g_infoAsked, asking, &g_heldSince, monoSec(), kSppHoldCapSec)) {
    case kBouncePhoneStarted:
        printf("[Wireless] the phone started the wireless setup itself and did not take the car's answer: the "
               "Android Auto Bluetooth service is registered again, so that it starts over with the car's start\n");
        return true;
    case kBounceCapped:
        printf("[Wireless] the phone keeps asking and its tries keep failing (held for %u s): the Android Auto "
               "Bluetooth service is registered again\n", (unsigned)(monoSec() - since));
        return true;
    case kBounceHeld:
        printf("[Wireless] the phone asked for the Bluetooth link %u s ago and retries by itself: the Android Auto "
               "Bluetooth service stays registered\n", ago);
        return false;
    case kBounceFree:
    default:
        return true;
    }
}

}  // namespace wifiretry
}  // namespace nbt

#endif // NBT_WIFI_RETRY
