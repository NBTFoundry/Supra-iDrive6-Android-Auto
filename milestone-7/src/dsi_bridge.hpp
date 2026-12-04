// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S15.
//
// NBT_DSI_BRIDGE: given NBT_DSI_FD (NBT Manager's capability `dsi`, bridge 1.19), every DsiClient of the daemon is
// a client NBT Manager holds for it (the NBT App SDK's nbt::app::Dsi): the manager opens the services the
// package's signed policy names and passes only the requests and notifications it allows. Without NBT_DSI_FD, the
// daemon's own DSI clients as before. Same contract as dsi_client.hpp: callbacks on one thread (the SDK's),
// sendRequest and setNotification false while not attached.
#ifndef NBT_DSI_BRIDGE_HPP
#define NBT_DSI_BRIDGE_HPP
#ifdef NBT_DSI_BRIDGE

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace nbt {

class DsiClient;

struct DsiBridge {
    // Whether NBT_DSI_FD was given (the first call sets the channel up, once per process). Always with
    // NBT_MANAGER_ONLY (nbt_manager_only.hpp): then a missing channel leaves every DSI client unattached.
#ifdef NBT_MANAGER_ONLY
    static bool managed() { return true; }
#else
    static bool managed();
#endif
    static bool open(DsiClient* c, const char* iface, const char* role, int major, int minor);
    static bool request(DsiClient* c, uint32_t id, const std::vector<uint8_t>& payload);
    static bool notify(DsiClient* c, uint32_t attr);

    // nbt::app::Dsi's handlers (user: the DsiClient).
    static void attached(int client, void* user);
    static void detached(int client, void* user);
    static void message(int client, uint32_t type, uint32_t id, uint32_t sequence, const uint8_t* body,
                        size_t size, void* user);
    static void refused(int client, unsigned reason, uint32_t id, void* user);
};

} // namespace nbt

#endif // NBT_DSI_BRIDGE
#endif
