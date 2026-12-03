// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S13 (cluster/cluster_auto.hpp).
#include "cluster/cluster_auto.hpp"

#include "cluster/hudterm.hpp"
#ifdef NBT_MOST_BRIDGE
#include "most/bridge.hpp"
#endif

#include <stdio.h>
#include <string.h>

namespace nbt {
namespace clusterauto {

const char* fromRegistry(const std::vector<most::RegistryEntry>& reg, uint16_t* host) {
    const uint16_t h = hudterm::terminalHost(reg);
    if (host) *host = h;
    return h ? "6wa" : "j29";
}

const char* resolve(const char* profile) {
    static const char* chosen = NULL;   // main's thread only: KombiNav::start(), then main's own look
    if (!profile || strcmp(profile, "auto") != 0) return profile;
    if (chosen) return chosen;
    std::vector<most::RegistryEntry> reg;
    bool have = false;
#ifdef NBT_MOST_BRIDGE
    have = most::Bridge::registryBeforeStart(kWaitMs, reg);
#endif
    if (!have) {
        chosen = "j29";
        printf("[ClusterAuto] cluster j29 (the KOMBI over SOME/IP): no MOST registry from NBT Manager within %d ms\n",
               kWaitMs);
        return chosen;
    }
    uint16_t host = 0;
    chosen = fromRegistry(reg, &host);
    if (host)
        printf("[ClusterAuto] cluster 6wa: the HUD terminal 82/00 is on MOST (host %04X, %u function blocks)\n",
               (unsigned)host, (unsigned)reg.size());
    else
        printf("[ClusterAuto] cluster j29 (the KOMBI over SOME/IP): no HUD terminal 82/00 among the %u function "
               "blocks on MOST\n", (unsigned)reg.size());
    return chosen;
}

} // namespace clusterauto
} // namespace nbt
