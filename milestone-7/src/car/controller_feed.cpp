// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S8 (car/controller_feed.hpp).
#include "car/controller_feed.hpp"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>

#include "most/bridge.hpp"

namespace nbt {
namespace car {

namespace {

void add(CcsEvent* out, int max, int& k, int kind, uint32_t key, int down, int delta, const char* what) {
    if (!out || k >= max) return;
    out[k].kind = kind;
    out[k].keycode = key;
    out[k].down = down;
    out[k].delta = delta;
    out[k].what = what;
    out[k].cancel = 0;
    ++k;
}

// The hard keys' bits in slot order (CcsDecoder: 0 MENU, 1 BACK, 2 OPTIONS, 3 COM, 4 MEDIA, 5 NAV, 6 MAP).
uint32_t slotBit(int slot) { return NBT_CONTROLLER_MENU << slot; }

} // namespace

FeedDecoder::FeedDecoder() : invert_(false), tilt_(0) {}

void FeedDecoder::configure(const CcsConfig& cfg) {
    applyCcsConfig(cfg, keys_);
    invert_ = cfg.invert;
}

uint32_t FeedDecoder::tiltKey(uint32_t keys) {
    const bool up = (keys & NBT_CONTROLLER_TILT_UP) != 0, down = (keys & NBT_CONTROLLER_TILT_DOWN) != 0;
    const bool left = (keys & NBT_CONTROLLER_TILT_LEFT) != 0, right = (keys & NBT_CONTROLLER_TILT_RIGHT) != 0;
    if (up && !left) return AAK_DPAD_UP;   // up, up-right
    if (right) return AAK_DPAD_RIGHT;      // right, right-down
    if (down) return AAK_DPAD_DOWN;        // down, down-left
    if (left) return AAK_DPAD_LEFT;        // left, left-up
    return 0;
}

int FeedDecoder::feed(uint32_t keys, bool connected, const controller::Event& e, CcsEvent* out, int max) {
    int k = 0;
    if (e.rotation) add(out, max, k, 2, AAK_ROTARY_CONTROLLER, 0, invert_ ? -e.rotation : e.rotation, "ROTARY");
    const uint32_t tk = tiltKey(keys);
    if (tk != tilt_) {
        if (tilt_) add(out, max, k, 1, tilt_, 0, 0, CcsDecoder::tiltName(tilt_));
        if (tk) add(out, max, k, 1, tk, 1, 0, CcsDecoder::tiltName(tk));
        tilt_ = tk;
    }
    if (e.released & NBT_CONTROLLER_PUSH) add(out, max, k, 1, AAK_DPAD_CENTER, 0, 0, "PUSH");
    if (e.pressed & NBT_CONTROLLER_PUSH) add(out, max, k, 1, AAK_DPAD_CENTER, 1, 0, "PUSH");
    for (int s = 0; s < CCS_SLOTS; ++s)
        if (e.released & slotBit(s)) add(out, max, k, 1, keys_.slotKey(s), 0, 0, CcsDecoder::slotName(s));
    for (int s = 0; s < CCS_SLOTS; ++s)
        if (e.pressed & slotBit(s)) add(out, max, k, 1, keys_.slotKey(s), 1, 0, CcsDecoder::slotName(s));
    if (!connected)
        for (int i = 0; i < k; ++i) out[i].cancel = 1;   // not a key the driver let go
    return k;
}

namespace {

// The process's one feed. Set up on the main thread before the MOST client starts, then only the bridge's thread
// touches it.
struct Feed {
    bool on;
    int fd;
    controller::Input input;
    FeedDecoder dec;
    ControllerFeed::KeysCb keys;
    void* keysUser;
    ControllerFeed::ActivityCb activity;
    void* activityUser;
};
Feed* g_feed = NULL;

void deliver(void*, const nbt_controller_wire_state& st, const controller::Event& e) {
    Feed& f = *g_feed;
    CcsEvent ev[FeedDecoder::kMaxEvents];
    const int n = f.dec.feed(st.keys, st.connected != 0, e, ev, FeedDecoder::kMaxEvents);
    bool reported = false;
    for (int i = 0; i < n; ++i) {
        if (ev[i].kind == 2)
            printf("[Knob] %s delta=%d -> AA relative key %u\n", ev[i].what, ev[i].delta, ev[i].keycode);
        else
            printf("[Knob] %s %s -> AA key %u%s%s\n", ev[i].what, ev[i].down ? "down" : "up", ev[i].keycode,
                   ev[i].keycode ? "" : " (unmapped, not sent)", ev[i].cancel ? " (the manager went quiet)" : "");
        if (f.keys && (ev[i].kind == 2 || ev[i].keycode)) f.keys(ev[i], f.keysUser);
        if (f.activity && !reported && !ev[i].cancel && (ev[i].kind == 2 || ev[i].down)) {
            f.activity(ev[i].what, f.activityUser);
            reported = true;
        }
    }
}

// The descriptor failed or hung up: every key held is let go (with `cancel`), and it is read no more.
bool end(int error) {
    printf("[Knob] NBT Manager's controller feed ended (errno %d)\n", error);
    const controller::Event e = g_feed->input.reset();
    if (e.released) deliver(NULL, g_feed->input.state(), e);
    return false;
}

// What is pending, as controller::Input::poll() reads it. False once the descriptor failed.
bool ready(void*, bool ended) {
    Feed& f = *g_feed;
    uint8_t bytes[NBT_CONTROLLER_WIRE_SIZE + 1];
    for (unsigned i = 0; i < 64; ++i) {
        const ssize_t n = recv(f.fd, bytes, sizeof(bytes), MSG_DONTWAIT);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (n <= 0) return end(n < 0 ? errno : 0);
        controller::Event e;
        if (f.input.feed(bytes, (size_t)n, &e) && (e.pressed || e.released || e.rotation))
            deliver(NULL, f.input.state(), e);
    }
    return ended ? end(0) : true;
}

// The first attach: NBT_CONTROLLER_FD, read on the bridge's thread.
bool open() {
    if (g_feed) return g_feed->on;
    g_feed = new Feed();   // never freed: the bridge's thread reads it for the process's life
    g_feed->fd = -1;
    const char* e = getenv("NBT_CONTROLLER_FD");
    if (!e || !*e) return false;
    char* end = NULL;
    const long fd = strtol(e, &end, 10);
    if (!end || *end || fd < 3 || fd > 1023 || fcntl((int)fd, F_GETFD) < 0) {
        printf("[Knob] NBT_CONTROLLER_FD=%s is no open descriptor: the controller's MOST messages instead\n", e);
        return false;
    }
    if (!most::Bridge::addSource((int)fd, &ready, NULL)) {
        printf("[Knob] NBT Manager's controller (fd %ld) needs its MOST socket too: the controller's MOST messages "
               "instead\n", fd);
        return false;
    }
    (void)fcntl((int)fd, F_SETFD, FD_CLOEXEC);   // not for the programs the daemon starts
    g_feed->fd = (int)fd;
    g_feed->on = true;
    printf("[Knob] iDrive controller from NBT Manager (fd %ld), while iDrive is held for Android Auto\n", fd);
    return true;
}

} // namespace

bool ControllerFeed::attachKeys(const CcsConfig& cfg, KeysCb cb, void* user) {
    if (!open()) return false;
    g_feed->dec.configure(cfg);
    g_feed->keys = cb;
    g_feed->keysUser = user;
    return true;
}

bool ControllerFeed::attachActivity(ActivityCb cb, void* user) {
    if (!open()) return false;
    g_feed->activity = cb;
    g_feed->activityUser = user;
    return true;
}

} // namespace car
} // namespace nbt
