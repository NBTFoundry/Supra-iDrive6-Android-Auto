// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: a test-only probe, never released.
#ifndef CLUSTER_CLUSTER_PROBE_HPP
#define CLUSTER_CLUSTER_PROBE_HPP

// Cluster probe (car test only, NBT_CLUSTER_PROBE=1, built with NBT_CLUSTER_PROBE): what the KOMBI's route-guidance
// panel (SOME/IP 0xB006, the J29 driver) shows of text of our own, in the instrument cluster and the HUD, with no
// phone. It takes the KombiNav worker's ticks (20 a second) while it runs and loops over these steps, each named in
// the panel's road-name line:
//   P1  no arrow, no distance                                   20 s
//   P2  no arrow, distance "3500" (the template's unit: ft)     20 s
//   P3  arrow 1 (straight on), distance "3500"                  20 s
//   P4  the road-name line counts at 1, 2, 5, 10 updates a second (in-place maneuver updates), 12 s each, then its
//       last count 4 s ("end <n>")
//   P5  arrow 1, the distance counts at 1, 2, 5, 10 a second (one distance frame each), 12 s each, then 4 s
//   P6  cleared (the factory cancel)                            10 s
// One [ClusterProbe] line per step: what was sent, how many, how long each send took and what the KOMBI refused.
// An iDrive route still wins (the worker yields before the probe); the exit clear is the worker's own.

namespace nbt {
namespace kombinav {

class ClusterDisplay;

class ClusterProbeHooks {
public:
    static bool active();
    // One worker tick: true when the probe had it (nothing else is drawn). j29: display is the J29 driver.
    static bool tick(ClusterDisplay* display, bool j29, double now);
};

} // namespace kombinav
} // namespace nbt

#endif
