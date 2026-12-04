// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S10 (audio/mic_feed.hpp).
#include "audio/mic_feed.hpp"
#ifdef NBT_MANAGER_ONLY
#include "nbt_manager_only.hpp"
#endif

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nbt/mic/input.hpp"

namespace nbt {

namespace {

const unsigned kRate = 16000;   // what the phone's mic channel takes (MicUplink's)

struct Feed {
    int fd;
    bool started;   // the thread runs (or ran)
    pthread_mutex_t lock;
    // Under lock.
    MicFeed::Callback cb;
    void* user;
    bool wanted;
    // The thread's.
    mic::Input input;
    bool on;
    unsigned reason;
    bool warnedRate;
};
Feed* g_feed = NULL;   // set at the first look, never freed (its thread runs for the process's life)
bool g_looked = false;

const char* reasonText(unsigned reason) {
    return reason == NBT_MIC_OFF_NOT_SHOWN     ? "Android Auto is not on screen"
           : reason == NBT_MIC_OFF_UNAVAILABLE ? "the car's microphone did not open; NBT Manager tries again"
                                               : "not asked for";
}

void deliver(void*, const int16_t* samples, size_t count, unsigned rate) {
    Feed& f = *g_feed;
    if (rate != kRate) {
        if (!f.warnedRate) printf("[Mic] NBT Manager's microphone is %u Hz, not %u: dropped\n", rate, kRate);
        f.warnedRate = true;
        return;
    }
    pthread_mutex_lock(&f.lock);
    const MicFeed::Callback cb = f.wanted ? f.cb : NULL;
    void* const user = f.user;
    pthread_mutex_unlock(&f.lock);
    if (cb) cb(reinterpret_cast<const uint8_t*>(samples), count * sizeof(int16_t), user);
}

// The state as the last datagram said, into the log on a change.
void noteState(Feed& f) {
    const bool on = f.input.on();
    const unsigned reason = f.input.reason();
    if (on == f.on && (on || reason == f.reason)) return;
    if (on)
        printf("[Mic] NBT Manager's microphone on (%u Hz)\n", f.input.rate());
    else
        printf("[Mic] NBT Manager's microphone off: %s (%u datagrams missed so far)\n", reasonText(reason),
               f.input.lost());
    f.on = on;
    f.reason = reason;
}

void* run(void*) {
    Feed& f = *g_feed;
    for (;;) {
        struct pollfd p;
        p.fd = f.fd;
        p.events = POLLIN;
        p.revents = 0;
        const int n = poll(&p, 1, 1000);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) break;
        if (!n) continue;
        if (!f.input.poll(f.fd, &deliver, NULL)) break;
        noteState(f);
    }
    printf("[Mic] NBT Manager's microphone feed ended (errno %d): no microphone until Android Auto starts again\n",
           errno);
    return NULL;
}

Feed* feed() {
    if (g_looked) return g_feed;
    g_looked = true;
    const char* e = getenv("NBT_MIC_FD");
    if (!e || !*e) return NULL;
    char* end = NULL;
    const long fd = strtol(e, &end, 10);
    if (!end || *end || fd < 3 || fd > 1023 || fcntl((int)fd, F_GETFD) < 0) {
        printf("[Mic] NBT_MIC_FD=%s is no open descriptor: the car's microphone directly\n", e);
        return NULL;
    }
    (void)fcntl((int)fd, F_SETFD, FD_CLOEXEC);   // not for the programs the daemon starts
    Feed* f = new Feed();
    f->fd = (int)fd;
    pthread_mutex_init(&f->lock, NULL);
    g_feed = f;
    printf("[Mic] the car's microphone through NBT Manager (fd %ld), while Android Auto is on screen\n", fd);
    return f;
}

} // namespace

bool MicFeed::available() {
    return feed() != NULL;
}

bool MicFeed::start(Callback cb, void* user) {
    Feed* f = feed();
#ifdef NBT_MANAGER_ONLY
    if (!f) {   // nbt_manager_only.hpp: the manager's microphone or none; true keeps MicUplink from its own capture
        static bool said = false;
        managerOnlyOff(&said, "Mic", "the capability mic (NBT_MIC_FD): the car's microphone");
        return true;
    }
#endif
    if (!f) return false;
    pthread_mutex_lock(&f->lock);
    f->cb = cb;
    f->user = user;
    f->wanted = true;
    pthread_mutex_unlock(&f->lock);
    if (!mic::Input::request(f->fd, true)) printf("[Mic] NBT Manager did not take the request (errno %d)\n", errno);
    if (!f->started) {
        pthread_t t;
        f->started = pthread_create(&t, NULL, &run, NULL) == 0;
        if (f->started)
            pthread_detach(t);
        else
            printf("[Mic] no thread for NBT Manager's microphone\n");
    }
    return true;
}

bool MicFeed::stop() {
    Feed* f = feed();
    if (!f) return false;
    pthread_mutex_lock(&f->lock);
    const bool was = f->wanted;
    f->wanted = false;
    pthread_mutex_unlock(&f->lock);
    if (was) (void)mic::Input::request(f->fd, false);
    return true;
}

} // namespace nbt
