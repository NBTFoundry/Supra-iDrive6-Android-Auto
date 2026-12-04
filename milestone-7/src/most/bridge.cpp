// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S6 (most/bridge.hpp).
#include "most/bridge.hpp"
#ifdef NBT_MANAGER_ONLY
#include "nbt_manager_only.hpp"
#endif

#include "most/client.hpp"
#include "most/registry.hpp"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <vector>

namespace nbt {
namespace most {

namespace {

// The one bridged client of this process (plain data: nothing runs before main).
struct Link {
    Client* client;
    int fd;
    uint32_t request;   // the last SEND's number
    uint32_t dropped;   // the host's count of records it could not deliver, last seen
};
Link g_link = { NULL, -1, 0, 0 };

// addSource()'s descriptor, read on the bridge's thread (plain data, set before the thread starts).
struct Source {
    int fd;
    bool (*ready)(void*, bool);
    void* user;
};
Source g_source = { -1, NULL, NULL };

// Records registryBeforeStart() read before start(), handed to the client first (seam S13). Allocated on first use:
// nothing runs before main.
struct Early {
    std::vector<std::vector<uint8_t> >* records;
    bool asked;
};
Early g_early = { NULL, false };
const size_t kEarlyMax = 64;   // the host's STATE records and the REGISTRY come first: a few records

long msSince(const struct timespec& t0) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)(t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000;
}

// NBT_MOST_FD as start() takes it: an open descriptor, else -1 (DSI).
long mostFd() {
    const char* e = getenv("NBT_MOST_FD");
    if (!e || !*e) return -1;
    char* end = NULL;
    long fd = strtol(e, &end, 10);
    return end && !*end && fd >= 3 && fd <= 1023 && fcntl((int)fd, F_GETFD) >= 0 ? fd : -1;
}

// Blocks until the host's socket has a record, reading the source meanwhile. False on an error.
bool waitRecord() {
    while (g_source.fd >= 0) {
        struct pollfd p[2] = { { g_link.fd, POLLIN, 0 }, { g_source.fd, POLLIN, 0 } };
        if (poll(p, 2, -1) < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (p[1].revents) {
            const bool ended = (p[1].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
            if (!g_source.ready(g_source.user, ended) || ended) {
                printf("[MOST] the bridge's other source (fd %d) failed: no longer read\n", g_source.fd);
                g_source.fd = -1;
            }
        }
        if (p[0].revents) return true;
    }
    return true;
}

void noteDropped(uint32_t dropped) {
    if (dropped == g_link.dropped) return;
    g_link.dropped = dropped;
    printf("[MOST] the bridge dropped %u records so far\n", dropped);
}

} // namespace

// The host's records, on this thread, in the client's own terms:
//   STATE     detached, registering, refused, comm-lost or up, and the client's address while up
//   REGISTRY  which device hosts which function block, as the DSI attribute gives it
//   MESSAGE   one message an `rx` rule lets through, already whole; handed to the client as the DSI message it would
//             have been (no transmission information: varTag 1, the client's "noinfo" class)
//   RESULT    a refused send counts as refused
void Bridge::state(Client& c, const nbt_most_wire_state& st) {
    noteDropped(st.dropped);
    pthread_mutex_lock(&c.lock_);
    c.attached_ = st.link != NBT_MOST_LINK_DETACHED;
    c.answered_ = st.link >= NBT_MOST_LINK_REFUSED;
    const uint32_t client = st.link >= NBT_MOST_LINK_COMM_LOST ? 1u : kClientRefused;
    if (client != c.clientId_ || st.address != c.deviceId_) ++c.identityEpoch_;   // a new registration, as DSI's
    c.clientId_ = client;
    c.deviceId_ = st.address;
    c.haveComm_ = st.link >= NBT_MOST_LINK_COMM_LOST;
    c.comm_ = st.link == NBT_MOST_LINK_UP ? kCommStateOk : 0;
    c.commOkSeen_ = c.haveComm_;
    c.updateStateLocked();   // unlocks
}
void Bridge::registry(Client& c, const nbt_most_wire_entry* entries, long count) {
    std::vector<RegistryEntry> reg((size_t)count);
    for (long i = 0; i < count; ++i) {
        reg[i].address = entries[i].address;
        reg[i].key = entries[i].key;
    }
    for (int i = 0; i < c.nRegListeners_; ++i) c.regListeners_[i].cb(reg, c.regListeners_[i].user);
}
void Bridge::message(Client& c, const nbt_most_wire_message& w) {
    noteDropped(w.dropped);
    Msg m;
    m.txType = 1;
    m.varTag = (w.flags & NBT_MOST_FLAG_NO_INFO) ? 1 : 2;
    m.varVal = 0;
    m.dst = w.dst;
    m.src = w.src;
    m.fblock = w.fblock;
    m.inst = w.inst;
    m.fkt = w.fkt;
    m.opType = w.op;
    m.hdrTag = w.tag;
    m.data.assign(w.data, w.data + w.length);
    std::vector<uint8_t> raw = buildMessage(m);
    c.onMessage(&raw[0], (uint32_t)raw.size());
}
void Bridge::refused(Client& c, const nbt_most_wire_result& r) {
    pthread_mutex_lock(&c.lock_);
    ++c.total_.sendRefused;
    if (c.total_.sent) --c.total_.sent;
    unsigned count = c.total_.sendRefused;
    pthread_mutex_unlock(&c.lock_);
    if (count <= 5 || count % 100 == 0) printf("[MOST] the bridge refused send #%u: code %u\n", r.request, (unsigned)r.code);
}
void Bridge::bad(Client& c) {
    pthread_mutex_lock(&c.lock_);
    ++c.total_.bad;
    pthread_mutex_unlock(&c.lock_);
}
void Bridge::detached(Client& c) {
    pthread_mutex_lock(&c.lock_);
    c.attached_ = false;
    c.answered_ = false;
    c.updateStateLocked();
}
// Checks as Client::send() does over DSI; the host checks again and answers with a RESULT.
bool Bridge::mayCount(Client& c, const Msg& m) {
    bool allowed = false;
    uint16_t key = registryKey(m.fblock, m.inst);
    for (int i = 0; i < c.nSendKeys_; ++i)
        if (c.sendKeys_[i] == key) allowed = true;
    bool shape = m.opType <= kOpStartAck && m.dst >= 0x0100 && m.dst <= 0x0FFF &&
                 m.data.size() <= NBT_MOST_WIRE_DATA_MAX;
    pthread_mutex_lock(&c.lock_);
    bool ok = allowed && shape && c.started_ && c.state_ == kUp;
    if (!ok) ++c.total_.sendRefused;
    pthread_mutex_unlock(&c.lock_);
    return ok;
}
void Bridge::sent(Client& c, bool ok) {
    pthread_mutex_lock(&c.lock_);
    if (ok) ++c.total_.sent;
    else ++c.total_.sendRefused;
    pthread_mutex_unlock(&c.lock_);
}

void Bridge::onRecord(Client& c, const uint8_t* p, size_t n) {
    switch (nbt_most_wire_type(p, n)) {
        case NBT_MOST_WIRE_STATE: {
            nbt_most_wire_state st;
            if (nbt_most_wire_decode_state(p, n, &st) != 0) break;
            state(c, st);
            return;
        }
        case NBT_MOST_WIRE_REGISTRY: {
            static nbt_most_wire_entry entries[NBT_MOST_WIRE_REGISTRY_MAX];
            long count = nbt_most_wire_decode_registry(p, n, entries, NBT_MOST_WIRE_REGISTRY_MAX);
            if (count < 0) break;
            registry(c, entries, count);
            return;
        }
        case NBT_MOST_WIRE_MESSAGE: {
            nbt_most_wire_message w;
            if (nbt_most_wire_decode_message(p, n, &w) != 0) break;
            message(c, w);
            return;
        }
        case NBT_MOST_WIRE_RESULT: {
            nbt_most_wire_result r;
            if (nbt_most_wire_decode_result(p, n, &r) != 0) break;
            if (r.code != NBT_MOST_SENT) refused(c, r);
            return;
        }
        default:
            break;
    }
    bad(c);
}

// A datagram socket has no end: the host lives as long as this process. Only an error ends the loop.
void* bridgeLoop(void*) {
    static uint8_t record[NBT_MOST_WIRE_RECORD_MAX];
    if (g_early.records) {
        for (size_t i = 0; i < g_early.records->size(); ++i) {
            const std::vector<uint8_t>& r = (*g_early.records)[i];
            if (!r.empty()) Bridge::onRecord(*g_link.client, &r[0], r.size());
        }
        delete g_early.records;
        g_early.records = NULL;
    }
    for (;;) {
        if (!waitRecord()) break;
        ssize_t n = recv(g_link.fd, record, sizeof(record), 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) break;
        if (n > 0) Bridge::onRecord(*g_link.client, record, (size_t)n);
    }
    printf("[MOST] NBT Manager's bridge failed: %s\n", strerror(errno));
    Bridge::detached(*g_link.client);
    return NULL;
}

bool Bridge::start(Client& c) {
    const char* e = getenv("NBT_MOST_FD");
#ifdef NBT_MANAGER_ONLY
    // nbt_manager_only.hpp: the manager's MOST or none; true keeps the client from opening its own DSI connection.
    static bool said = false;
    if (!e || !*e || mostFd() < 0) {
        managerOnlyOff(&said, "MOST", "the capability most (NBT_MOST_FD): MOST");
        return true;
    }
#endif
    if (!e || !*e || g_link.client) return false;
    long fd = mostFd();
    if (fd < 0) {
        printf("[MOST] NBT_MOST_FD=%s is no open descriptor: DSI instead\n", e);
        return false;
    }
    (void)fcntl((int)fd, F_SETFD, FD_CLOEXEC);   // not for the programs the daemon starts
    g_link.client = &c;
    g_link.fd = (int)fd;
    pthread_t tid;
    if (pthread_create(&tid, NULL, &bridgeLoop, NULL) != 0) {
        printf("[MOST] no thread for NBT Manager's bridge: DSI instead\n");
        g_link.client = NULL;
        g_link.fd = -1;
        return false;
    }
    pthread_detach(tid);
    printf("[MOST] client %s through NBT Manager's bridge (fd %d): the manager registers it and its device controls "
           "(%d keys here, the package's own there)\n", c.name_, g_link.fd, c.nKeys_);
    return true;
}

bool Bridge::registryBeforeStart(int waitMs, std::vector<RegistryEntry>& out) {
    out.clear();
    const long fd = mostFd();
    if (fd < 0 || g_link.client || g_early.asked) return false;
    g_early.asked = true;
    g_early.records = new std::vector<std::vector<uint8_t> >();
    static uint8_t record[NBT_MOST_WIRE_RECORD_MAX];
    static nbt_most_wire_entry entries[NBT_MOST_WIRE_REGISTRY_MAX];
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    while (g_early.records->size() < kEarlyMax) {
        const long left = waitMs - msSince(t0);
        if (left <= 0) return false;
        struct pollfd p = { (int)fd, POLLIN, 0 };
        const int r = poll(&p, 1, (int)left);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        const ssize_t n = recv((int)fd, record, sizeof(record), 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return false;
        if (n == 0) continue;
        g_early.records->push_back(std::vector<uint8_t>(record, record + n));
        if (nbt_most_wire_type(record, (size_t)n) != NBT_MOST_WIRE_REGISTRY) continue;
        const long count = nbt_most_wire_decode_registry(record, (size_t)n, entries, NBT_MOST_WIRE_REGISTRY_MAX);
        if (count < 0) continue;
        for (long i = 0; i < count && i < (long)NBT_MOST_WIRE_REGISTRY_MAX; ++i) {
            RegistryEntry e;
            e.address = entries[i].address;
            e.key = entries[i].key;
            out.push_back(e);
        }
        return true;
    }
    return false;
}

bool Bridge::active(const Client& c) { return g_link.client == &c; }

bool Bridge::addSource(int fd, bool (*ready)(void*, bool), void* user) {
    if (fd < 0 || !ready || g_source.fd >= 0 || g_link.client || mostFd() < 0) return false;
    g_source.ready = ready;
    g_source.user = user;
    g_source.fd = fd;
    return true;
}

bool Bridge::send(Client& c, const Msg& m, bool (*guard)(const Msg&, void*), void* user) {
    if (!mayCount(c, m)) return false;
    nbt_most_wire_message w;
    memset(&w, 0, sizeof(w));
    w.op = m.opType;
    w.dst = m.dst;
    w.fblock = m.fblock;
    w.inst = m.inst;
    w.fkt = m.fkt;
    w.tag = m.hdrTag;
    w.data = m.data.empty() ? NULL : &m.data[0];
    w.length = m.data.size();
    uint8_t record[NBT_MOST_WIRE_RECORD_MAX];
    pthread_mutex_lock(&c.sendLock_);
    if (guard) {
        Msg actual = m;
        pthread_mutex_lock(&c.lock_);
        actual.src = (uint16_t)c.deviceId_;
        pthread_mutex_unlock(&c.lock_);
        if (!guard(actual, user)) {
            pthread_mutex_unlock(&c.sendLock_);
            sent(c, false);
            return false;
        }
    }
    w.request = ++g_link.request;
    long n = nbt_most_wire_encode_message(NBT_MOST_WIRE_SEND, &w, record, sizeof(record));
    bool ok = n > 0 && ::send(g_link.fd, record, (size_t)n, 0) == (ssize_t)n;
    pthread_mutex_unlock(&c.sendLock_);
    sent(c, ok);
    return ok;
}

} // namespace most
} // namespace nbt
