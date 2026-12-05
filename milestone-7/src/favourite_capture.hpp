// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S24.
//
// NBT_FAVOURITE_CAPTURE: the favourites strip (tools/favourite_overlay.cpp) without LayerManagerControl. Copies of
// iDrive's favourites bar and the strip's surface (1283, NBT_PANEL's third) shown or hidden come from NBT Manager's
// capability `capture` (bridge 1.22, the NBT App SDK's nbt::app::Capture on NBT_CAPTURE_FD); the panel size from QNX
// Screen (S21). The manager composes the panel (S11), so the strip's place in the render order is its own and the
// probe-v3 composition is never used. Without NBT_CAPTURE_FD, LayerManagerControl as before; with NBT_MANAGER_ONLY
// the strip is then off.
#ifndef NBT_FAVOURITE_CAPTURE_HPP
#define NBT_FAVOURITE_CAPTURE_HPP

namespace nbt {
namespace favcap {

#ifdef NBT_MANAGER_ONLY
inline bool managed() { return true; }
#else
bool managed();   // NBT_CAPTURE_FD given
#endif
// The channel opened and the panel's size in `w`, `h`: false (the strip stays off) without either.
bool start(int* w, int* h);
// The overlay's two LayerManagerControl commands (`input` its argv, input[0] the tool): `set surface 1283 visibility
// <0|1>` and `dump surface 256 to <file>` (the copy written there). 0 done, 1 not done, -1 any other command.
int command(const char* const* input);
// The strip's surface shown or hidden: false when the manager did not.
bool bar(bool visible);

}  // namespace favcap
}  // namespace nbt

#endif
