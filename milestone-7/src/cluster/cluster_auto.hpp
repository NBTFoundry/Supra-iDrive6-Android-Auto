// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S13.
#ifndef CLUSTER_CLUSTER_AUTO_HPP
#define CLUSTER_CLUSTER_AUTO_HPP

// NBT_CLUSTER=auto, built with NBT_CLUSTER_AUTO: the cluster driver is worked out from the car's MOST registry instead
// of being chosen by hand. A registry with the F-series HUD terminal (function block 82/00 on a ring node, the host
// HudTerminal itself takes) gives "6wa"; any other gives "j29", the KOMBI over SOME/IP. Worked out once, before the
// MOST client starts: over NBT Manager's bridge (seam S6) the host's first registry is waited for, up to kWaitMs, and
// the records read meanwhile still reach the client. Without the bridge, or with no registry in time: "j29",
// NBT-AAD's own default. The one hook: clusterProfile() (nbt_env.hpp).

#include <stdint.h>
#include <vector>

#include "most/registry.hpp"

namespace nbt {
namespace clusterauto {

const int kWaitMs = 3000;

// Pure: the driver for a registry, "6wa" or "j29"; *host is the HUD terminal's address, 0 for none.
const char* fromRegistry(const std::vector<most::RegistryEntry>& reg, uint16_t* host);

// `profile` itself unless it is "auto"; then the driver for this car, worked out on the first such call and kept.
const char* resolve(const char* profile);

} // namespace clusterauto
} // namespace nbt

#endif
