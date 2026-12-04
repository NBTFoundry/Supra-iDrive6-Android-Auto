// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S15 (dsi_bridge.hpp).
#ifdef NBT_DSI_BRIDGE

#include "dsi_bridge.hpp"
#include "dsi_client.hpp"
#ifdef NBT_MANAGER_ONLY
#include "nbt_manager_only.hpp"
#endif

#include "nbt/app/dsi.hpp"
#include "nbt/dsi_wire.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {

namespace {

pthread_once_t g_once = PTHREAD_ONCE_INIT;
bool g_managed = false;
app::Dsi* g_dsi = NULL;  // the process's channel, kept until it ends
pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
DsiClient* g_clients[NBT_DSI_CLIENTS];  // by the manager's client number

void setup() {
    const char* fd = getenv("NBT_DSI_FD");
    g_managed = fd && *fd;
    if (!g_managed) return;
    g_dsi = new app::Dsi();
    if (g_dsi->init()) {
        printf("[DsiBridge] DSI services through NBT Manager (fd %s)\n", fd);
    } else {
        printf("[DsiBridge] NBT_DSI_FD=%s is not a channel: no DSI service will open\n", fd);
        delete g_dsi;
        g_dsi = NULL;
    }
}

void remember(int client, DsiClient* c) {
    if (client < 0 || client >= static_cast<int>(NBT_DSI_CLIENTS)) return;
    pthread_mutex_lock(&g_lock);
    g_clients[client] = c;
    pthread_mutex_unlock(&g_lock);
}

int number(const DsiClient* c) {
    int found = -1;
    pthread_mutex_lock(&g_lock);
    for (unsigned i = 0; i < NBT_DSI_CLIENTS && found < 0; ++i) {
        if (g_clients[i] == c) found = static_cast<int>(i);
    }
    pthread_mutex_unlock(&g_lock);
    return found;
}

const char* why(int error) {
    switch (error) {
        case EACCES: return "not in the package's DSI policy";
        case ENODEV: return "no such service on this head unit";
        case EBUSY: return "open already";
        case ETIMEDOUT: return "no answer from NBT Manager";
        default: return strerror(error);
    }
}

} // namespace

#ifndef NBT_MANAGER_ONLY
bool DsiBridge::managed() {
    pthread_once(&g_once, setup);
    return g_managed;
}
#endif

bool DsiBridge::open(DsiClient* c, const char* iface, const char* role, int major, int minor) {
    char name[NBT_DSI_WIRE_NAME_MAX + 2];
    pthread_once(&g_once, setup);
#ifdef NBT_MANAGER_ONLY
    static bool said = false;
    if (!g_dsi) managerOnlyOff(&said, "DsiBridge", "the capability dsi (NBT_DSI_FD): iDrive's DSI services");
#endif
    if (!g_dsi || !iface || !role) return false;
    if (number(c) >= 0) { printf("[DsiBridge] open: this client is already open\n"); return false; }
    snprintf(name, sizeof(name), "%s.%s", role, iface);
    app::Dsi::Handlers handlers;
    memset(&handlers, 0, sizeof(handlers));
    handlers.attached = &DsiBridge::attached;
    handlers.detached = &DsiBridge::detached;
    handlers.message = &DsiBridge::message;
    handlers.refused = &DsiBridge::refused;
    handlers.user = c;
    // The handlers know `c` already: `attached` may come before open() returns.
    const int client = g_dsi->open(name, handlers, 3000);
    if (client < 0) {
        printf("[DsiBridge] %s %d.%d not opened: %s\n", name, major, minor, why(errno));
        return false;
    }
    remember(client, c);
    printf("[DsiBridge] %s (asked for %d.%d) opened through NBT Manager as client %d\n", name, major, minor,
           client);
    return true;
}

bool DsiBridge::request(DsiClient* c, uint32_t id, const std::vector<uint8_t>& payload) {
    const int client = number(c);
    if (!g_dsi || client < 0 || !c->attached_) {
        printf("[DsiBridge] request 0x%x: not attached\n", id);
        return false;
    }
    if (g_dsi->request(client, id, payload.empty() ? NULL : &payload[0], payload.size())) return true;
    printf("[DsiBridge] request 0x%x: the channel failed (%s)\n", id, strerror(errno));
    return false;
}

bool DsiBridge::notify(DsiClient* c, uint32_t attr) {
    const int client = number(c);
    if (!g_dsi || client < 0 || !c->attached_) return false;
    return g_dsi->notify(client, attr);
}

void DsiBridge::attached(int client, void* user) {
    DsiClient* c = static_cast<DsiClient*>(user);
    remember(client, c);
    c->attached_ = true;
    if (c->attachedCb_) c->attachedCb_(c, c->user_);
}

void DsiBridge::detached(int client, void* user) {
    DsiClient* c = static_cast<DsiClient*>(user);
    remember(client, c);
    c->attached_ = false;
    if (c->detachedCb_) c->detachedCb_(c, c->user_);
}

void DsiBridge::message(int client, uint32_t type, uint32_t id, uint32_t sequence, const uint8_t* body, size_t size,
                        void* user) {
    DsiClient* c = static_cast<DsiClient*>(user);
    remember(client, c);
    if (c->dataCb_) c->dataCb_(c, type, id, sequence, body, static_cast<uint32_t>(size), c->user_);
}

void DsiBridge::refused(int client, unsigned reason, uint32_t id, void*) {
    static const char* const kWhy[] = {"", "not declared", "not attached", "busy", "malformed",
                                       "request not in the policy", "notification not in the policy",
                                       "client not open"};
    printf("[DsiBridge] client %d: 0x%x went nowhere: %s\n", client, id,
           reason < sizeof(kWhy) / sizeof(kWhy[0]) ? kWhy[reason] : "?");
}

} // namespace nbt

#endif // NBT_DSI_BRIDGE
