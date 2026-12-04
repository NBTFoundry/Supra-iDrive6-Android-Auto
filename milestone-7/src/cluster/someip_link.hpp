// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S12.
#ifndef SOMEIP_LINK_HPP
#define SOMEIP_LINK_HPP

// The instrument cluster's SOME/IP through NBT Manager (capability `someip`, bridge 1.18): given NBT_SOMEIP_FD, the
// daemon's TCP connections to the KOMBI (160.48.199.96:30502: route guidance, the media list) are links NBT Manager
// opens, letting out only the requests the package's signed policy names. Each link behaves like the TCP connection
// (whole SOME/IP messages both ways, end of file when it ends). The emergency cancel goes as last words NBT Manager
// delivers even after this process ended. Built with NBT_SOMEIP_LINK; without the variable (an older manager, or no
// grant), the daemon connects to the KOMBI itself. The /dev/bpf sniff of the media list stays as it is.

#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "nbt/app/someip.hpp"
#ifdef NBT_MANAGER_ONLY
#include <errno.h>
#include "nbt_manager_only.hpp"
#endif

namespace nbt {

const char kSomeipKombiHost[] = "160.48.199.96";
const uint16_t kSomeipKombiPort = 30502;
const uint32_t kSomeipKombiIp = 0xA030C760u;  // 160.48.199.96, host order

// The channel once opened; NULL without NBT_SOMEIP_FD. Read as is by a signal handler.
inline app::Someip*& someipSlot() {
    static app::Someip* slot = NULL;
    return slot;
}

inline void someipOpen() {
    const char* fd = getenv("NBT_SOMEIP_FD");
    if (!fd || !*fd) return;
    app::Someip* link = new app::Someip();
    if (link->init()) {
        printf("[SOMEIP] NBT Manager opens the KOMBI's connections (NBT_SOMEIP_FD)\n");
        someipSlot() = link;
    } else {
        delete link;
    }
}

// NBT Manager's channel, opened on first use (never from a signal handler), or NULL.
inline app::Someip* someipManaged() {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, someipOpen);
    return someipSlot();
}

// When NBT Manager carries the connection to `host`:`port` (the KOMBI): true, with *fd the link, its reads and writes
// timing out after io_ms, or -1 and errno (EACCES: not in the policy). False: connect directly.
// With NBT_MANAGER_ONLY (nbt_manager_only.hpp) always true: any other connection, or none granted, is -1 (EACCES).
inline bool someipConnect(const char* host, int port, int connect_ms, int io_ms, int* fd) {
#ifdef NBT_MANAGER_ONLY
    if (!host || strcmp(host, kSomeipKombiHost) != 0 || port != kSomeipKombiPort || !someipManaged()) {
        static bool said = false;
        if (!someipManaged()) managerOnlyOff(&said, "SOMEIP", "the capability someip (NBT_SOMEIP_FD): the KOMBI");
        *fd = -1;
        errno = EACCES;
        return true;
    }
#endif
    if (!host || strcmp(host, kSomeipKombiHost) != 0 || port != kSomeipKombiPort) return false;
    app::Someip* link = someipManaged();
    if (!link) return false;
    *fd = link->connect("kombi", connect_ms);
    if (*fd >= 0 && io_ms > 0) {
        struct timeval tv;
        tv.tv_sec = io_ms / 1000;
        tv.tv_usec = (io_ms % 1000) * 1000;
        setsockopt(*fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(*fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
    return true;
}

// Async-signal-safe. When NBT Manager carries the KOMBI and `to` is it: sends the `count` messages laid end to end
// in `messages` (their sizes in `sizes`) as last words, waiting for no answer, and returns true. False: send them
// directly.
inline bool someipSendNow(const struct sockaddr_in& to, const uint8_t* messages, const size_t* sizes, size_t count) {
    app::Someip* link = someipSlot();
#ifdef NBT_MANAGER_ONLY
    if (!link || to.sin_addr.s_addr != htonl(kSomeipKombiIp) || to.sin_port != htons(kSomeipKombiPort)) return true;
#endif
    if (!link || to.sin_addr.s_addr != htonl(kSomeipKombiIp) || to.sin_port != htons(kSomeipKombiPort)) return false;
    const uint8_t* each[8];
    size_t offset = 0;
    if (count > 8) count = 8;
    for (size_t i = 0; i < count; ++i) {
        each[i] = messages + offset;
        offset += sizes[i];
    }
    link->send_now("kombi", each, sizes, count);
    return true;
}

}  // namespace nbt

#endif  // SOMEIP_LINK_HPP
