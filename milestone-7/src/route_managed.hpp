// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S22.
//
// NBT_ROUTE_MANAGED: whether iDrive guides a route of its own comes from NBT Manager's car data
// (navigation.guidanceStatus, which the adapter reads and sends as "route <n>" on the control port, the last one also
// in /dev/shmem/nbt-aad-route for a daemon that starts later) instead of NBT-AAD's `sloginfo -w` watch. A status
// above 0 is a route: the cluster's arrows yield to it (KombiNav) until a new Android Auto route takes over or the
// status changes. Without the car-data grant no word comes, and the arrows never yield.
#ifndef NBT_ROUTE_MANAGED_HPP
#define NBT_ROUTE_MANAGED_HPP

#ifdef NBT_ROUTE_MANAGED

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {
namespace routewatch {

inline volatile int& statusRef() {
    static volatile int status = -1;   // -1: no word yet
    return status;
}
inline volatile int& releasedRef() {
    static volatile int released = 0;   // a new Android Auto route took over this status
    return released;
}
inline void set(int value, const char* from) {
    if (value != statusRef()) {
        printf("[KombiNav] iDrive guidance status %d -> %d (%s)%s\n", (int)statusRef(), value, from,
               value > 0 ? ": the arrows yield to iDrive's route" : "");
        releasedRef() = 0;
    }
    statusRef() = value;
}
// The control port's "route <n>"; false for any other word.
inline bool word(const char* buf) {
    if (strncmp(buf, "route ", 6) != 0) return false;
    set(atoi(buf + 6), "NBT Manager's car data");
    return true;
}
// Instead of starting the watch: the last status the adapter saw, once.
inline void begin() {
    static bool done = false;
    if (done) return;
    done = true;
    printf("[KombiNav] iDrive-route yield from NBT Manager's car data (navigation.guidanceStatus), no sloginfo\n");
    FILE* f = fopen("/dev/shmem/nbt-aad-route", "r");
    int value = -1;
    if (f && fscanf(f, "route %d", &value) == 1) set(value, "/dev/shmem/nbt-aad-route");
    if (f) fclose(f);
}
inline bool active() { return statusRef() > 0 && !releasedRef(); }
inline void release() { releasedRef() = 1; }

}  // namespace routewatch
}  // namespace nbt

#define NBT_ROUTE_ACTIVE(watch) nbt::routewatch::active()
#define NBT_ROUTE_RELEASE(watch) nbt::routewatch::release()

#else

#define NBT_ROUTE_ACTIVE(watch) (watch).active()
#define NBT_ROUTE_RELEASE(watch) (watch).release()

#endif  // NBT_ROUTE_MANAGED
#endif  // NBT_ROUTE_MANAGED_HPP
