// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S6.
#ifndef MOST_BRIDGE_HPP
#define MOST_BRIDGE_HPP

// NBT Manager's `most` socket as the MOST client's transport, instead of DSI. Built with NBT_MOST_BRIDGE (and this
// file's .cpp, with the NBT App SDK's nbt/most_wire.h); the client calls in at two places (client.cpp: start, send)
// and does the rest as over DSI. The manager's host registers the client and the device controls its package
// declares, joins segments, drops transmit status and checks every send against the package's `tx` rules
// (the manager's docs/most-bridge.md).

#include "most/msg.hpp"
#include "most/registry.hpp"
#include "nbt/most_wire.h"   // the NBT App SDK's copy of NBT Manager's record codec
#include <pthread.h>
#include <vector>

namespace nbt {
namespace most {

class Client;

class Bridge {
public:
    // NBT_MOST_FD names an open descriptor: `c` runs over it from now on (true). Otherwise false: DSI.
    static bool start(Client& c);
    static bool active(const Client& c);
    // One SEND record, after the same checks as over DSI.
    // guard: Client::sendGuarded's, run under the send lock with the registered source, before the message goes
    static bool send(Client& c, const Msg& m, bool (*guard)(const Msg& actual, void* user) = NULL, void* user = NULL);
    // Another descriptor this thread reads (seam S8: NBT Manager's controller feed, car/controller_feed.hpp), before
    // start(): `ready` runs here whenever it is readable, so what it delivers reaches the consumers on the thread their
    // MOST messages do. `ended`: it hung up or failed, and is read no more after this call; nor after one that returns
    // false. False when the client is not to run over the bridge (NBT_MOST_FD names no open descriptor) or a source is
    // already set.
    static bool addSource(int fd, bool (*ready)(void* user, bool ended), void* user);
    // Before start(), once (seam S13, cluster/cluster_auto.hpp): waits up to waitMs for the host's first REGISTRY
    // record and gives its entries. The records read meanwhile are kept and handed to the client first once start()
    // runs, so it misses none. False without NBT_MOST_FD, after start() or a first call, or with no registry in time.
    static bool registryBeforeStart(int waitMs, std::vector<RegistryEntry>& out);

private:
    friend void* bridgeLoop(void*);
    static void onRecord(Client& c, const uint8_t* p, size_t n);
    // The host's records in the client's own terms (the client's friend: its private state).
    static void state(Client& c, const nbt_most_wire_state& st);
    static void registry(Client& c, const nbt_most_wire_entry* entries, long count);
    static void message(Client& c, const nbt_most_wire_message& w);
    static void refused(Client& c, const nbt_most_wire_result& r);
    static void bad(Client& c);
    static void detached(Client& c);
    static bool mayCount(Client& c, const Msg& m);
    static void sent(Client& c, bool ok);
};

void* bridgeLoop(void*);

} // namespace most
} // namespace nbt

#endif
