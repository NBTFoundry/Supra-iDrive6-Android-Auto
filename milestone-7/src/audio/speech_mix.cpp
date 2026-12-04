// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S9 (audio/speech_mix.hpp).
#include "audio/speech_mix.hpp"
#ifdef NBT_MANAGER_ONLY
#include "nbt_manager_only.hpp"
#endif

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "audio/focus_volume_quiet.hpp"
#include "nbt/app/audio_mix.hpp"

namespace nbt {

namespace {

const size_t kQueueBytes = 256 * 1024;   // 8 s of 16 kHz mono: longer than a prompt
const size_t kRecordMax = 4096;          // a frame's audio is queued in parts of this size at most
const uint64_t kRetryMs = 5000;
const uint64_t kStopWaitMs = 1000;
const uint64_t kFocusPollMs = 40;   // while a prompt is at the mixer: its focus reports read this often

uint64_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

// The queue holds records: a type byte ('B' rate u32 channels u8, 'P' audio, 'E'), a 16-bit length, the payload.
struct Mix {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_cond_t idle;
    pthread_t thread;
    // Under lock.
    uint8_t* queue;
    size_t head, used;
    bool connected;   // the thread's connection is up
    bool dropping;    // the prompt in progress is dropped
    bool stopping, running;
    uint64_t retryAt;
    SpeechMix::Counts counts;
    // The thread's.
    app::MixPrompts prompts;
    bool begun;       // a 'B' went out on this connection: its 'P' and 'E' may follow
    unsigned played[3];
    unsigned sent;    // prompts begun on this connection
    unsigned cleared; // prompts over when the pill was last given back
    int focus;        // the mixer's last focus report (app::kMixFocus*)
    bool focusSeen;   // this mixer reports the focus (an older one does not)
};
Mix* g_mix = NULL;   // set at init(), never freed (the sending thread runs for the process's life)

size_t space(const Mix& m) {
    return kQueueBytes - m.used;
}

void putBytes(Mix& m, const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) m.queue[(m.head + m.used + i) % kQueueBytes] = data[i];
    m.used += len;
}

// Under lock. False when it did not fit.
bool put(Mix& m, uint8_t type, const uint8_t* data, size_t len) {
    if (space(m) < 3 + len) return false;
    const uint8_t header[3] = {type, (uint8_t)len, (uint8_t)(len >> 8)};
    putBytes(m, header, 3);
    putBytes(m, data, len);
    pthread_cond_signal(&m.wake);
    return true;
}

// Under lock, with used >= 3: the oldest record out, its payload into `out` (kRecordMax).
uint8_t take(Mix& m, uint8_t* out, size_t* len) {
    uint8_t header[3];
    for (size_t i = 0; i < 3; ++i) header[i] = m.queue[(m.head + i) % kQueueBytes];
    *len = header[1] | (size_t)header[2] << 8;
    for (size_t i = 0; i < *len; ++i) out[i] = m.queue[(m.head + 3 + i) % kQueueBytes];
    m.head = (m.head + 3 + *len) % kQueueBytes;
    m.used -= 3 + *len;
    return header[0];
}

void deadline(struct timespec* ts, uint64_t ms) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    const uint64_t ns = (uint64_t)tv.tv_usec * 1000u + (ms % 1000u) * 1000000u;
    ts->tv_sec = tv.tv_sec + (time_t)(ms / 1000u) + (time_t)(ns / 1000000000u);
    ts->tv_nsec = (long)(ns % 1000000000u);
}

// The nav prompt focus, for the volume pill (audio/focus_volume_quiet.hpp, as the daemon's own speech path sets it):
// the car's volume steps while the focus is asked for or given back are not the driver's, and while it is held the
// knob sets the navigation volume.
void focusState(bool busy, bool routed) {
    focusVolumeQuiet().set(busy, routed, nowMs());
}

// The thread: the mixer's focus reports since the last look.
void noteFocus(Mix& m) {
    for (int f = m.prompts.take_focus(); f >= 0; f = m.prompts.take_focus()) {
        m.focusSeen = true;
        m.focus = f;
        focusState(f == app::kMixFocusAsking || f == app::kMixFocusReturning, f == app::kMixFocusHeld);
    }
}

unsigned over(const Mix& m) {
    return m.played[0] + m.played[1] + m.played[2];
}

// A prompt is at the mixer, or its focus not yet given back: its reports are read often.
bool watching(const Mix& m) {
    return m.sent > over(m) || (m.focusSeen && m.focus != app::kMixFocusNone);
}

// The thread: the mixer's outcomes since the last look, into the counts and the log.
void notePlayed(Mix& m) {
    noteFocus(m);
    static const char* const kWhere[3] = {"dropped by the mixer", "on the navigation prompter", "in the mix"};
    for (int w = 0; w < 3; ++w) {
        const unsigned n = m.prompts.played(w);
        if (n == m.played[w]) continue;
        printf("[Speech] %u prompt(s) %s\n", n - m.played[w], kWhere[w]);
        pthread_mutex_lock(&m.lock);
        (w == app::kMixPromptDropped ? m.counts.lost : w == app::kMixPromptPrompter ? m.counts.prompter : m.counts.mix) +=
            n - m.played[w];
        pthread_mutex_unlock(&m.lock);
        m.played[w] = n;
    }
    // A prompt over with no focus held (in the mix, or an older mixer that reports none): the pill, quiet from the
    // prompt's start, is the driver's again.
    if (over(m) != m.cleared) {
        m.cleared = over(m);
        if (m.focus == app::kMixFocusNone) focusState(false, false);
    }
}

// The thread, without the lock: a new connection.
bool connect(Mix& m) {
    const bool ok = m.prompts.open();
    m.begun = false;
    memset(m.played, 0, sizeof(m.played));
    m.sent = m.cleared = 0;
    m.focus = app::kMixFocusNone;
    m.focusSeen = false;
    return ok;
}

void* run(void*) {
    Mix& m = *g_mix;
    uint8_t* record = (uint8_t*)malloc(kRecordMax);
    pthread_mutex_lock(&m.lock);
    while (record && !(m.stopping && (!m.used || !m.connected))) {
        const uint64_t now = nowMs();
        if (!m.connected && now >= m.retryAt && !m.stopping) {
            pthread_mutex_unlock(&m.lock);
            const bool ok = connect(m);
            pthread_mutex_lock(&m.lock);
            m.connected = ok;
            m.retryAt = nowMs() + kRetryMs;
            if (ok) printf("[Speech] NBT Manager's mixer takes the prompts again\n");
        }
        if (!m.used || !m.connected) {
            struct timespec ts;
            deadline(&ts, m.connected ? (watching(m) ? kFocusPollMs : 1000) : m.retryAt > now ? m.retryAt - now : 1);
            pthread_cond_timedwait(&m.wake, &m.lock, &ts);
            if (m.connected && !m.used) {
                pthread_mutex_unlock(&m.lock);
                notePlayed(m);
                pthread_mutex_lock(&m.lock);
            }
            continue;
        }
        size_t len = 0;
        const uint8_t type = take(m, record, &len);
        pthread_mutex_unlock(&m.lock);
        bool sent = true;
        if (type == 'B') {
            const int rate = (int)(record[0] | record[1] << 8 | record[2] << 16 | (uint32_t)record[3] << 24);
            sent = m.prompts.begin(rate, record[4]);
            m.begun = sent;
            if (sent) ++m.sent;
        } else if (type == 'P' && m.begun) {
            sent = m.prompts.write(record, len);
        } else if (type == 'E' && m.begun) {
            sent = m.prompts.end();
            m.begun = false;
        }
        if (sent) notePlayed(m);
        pthread_mutex_lock(&m.lock);
        if (!sent || !m.prompts.is_open()) {
            if (m.connected) printf("[Speech] NBT Manager's mixer went away: prompts in the browser mix until it is back\n");
            if (m.connected) focusState(false, false);   // whatever it held, it gave back on closing
            m.connected = false;
            m.dropping = true;   // the rest of this prompt
            m.retryAt = nowMs();  // once at once, then every kRetryMs
        }
    }
    m.running = false;
    pthread_cond_broadcast(&m.idle);
    pthread_mutex_unlock(&m.lock);
    free(record);
    return NULL;
}

} // namespace

bool SpeechMix::init() {
    if (g_mix) return true;
    const char* off = getenv("NBT_SPEECH_MIX");
    const char* mixer = getenv("NBT_AUDIO_MIXER");
#ifdef NBT_MANAGER_ONLY
    // nbt_manager_only.hpp: the mixer or no prompts; true keeps SpeechOut from its own endpoint.
    if (!mixer || !*mixer) {
        static bool said = false;
        managerOnlyOff(&said, "Speech", "its audio mixer (NBT_AUDIO_MIXER): voice prompts");
        return true;
    }
    off = NULL;
#endif
    if ((off && strcmp(off, "0") == 0) || !mixer || !*mixer) return false;
    Mix* m = new Mix();
    m->queue = (uint8_t*)malloc(kQueueBytes);
    if (!m->queue || !connect(*m)) {
        m->prompts.close();
        free(m->queue);
        delete m;
#ifdef NBT_MANAGER_ONLY
        printf("[Speech] NBT Manager's mixer %s does not take prompts: no voice prompts\n", mixer);
        return true;
#else
        printf("[Speech] NBT Manager's mixer %s does not take prompts: the daemon's own nav prompt channel\n", mixer);
        return false;
#endif
    }
    pthread_mutex_init(&m->lock, NULL);
    pthread_cond_init(&m->wake, NULL);
    pthread_cond_init(&m->idle, NULL);
    m->connected = true;
    m->running = true;
    g_mix = m;
    if (pthread_create(&m->thread, NULL, &run, NULL) != 0) {
        m->running = false;
        m->connected = false;
        m->stopping = true;
        printf("[Speech] no thread for NBT Manager's mixer: guidance in the browser mix\n");
        return true;   // g_mix stays: takesPrompt() is false, frames are dropped
    }
    pthread_detach(m->thread);
    printf("[Speech] spoken nav prompts through NBT Manager's mixer (%s): the car's nav prompt channel when it gives "
           "the focus, else the mix, other sound lowered meanwhile\n", mixer);
    return true;
}

bool SpeechMix::on() {
    return g_mix != NULL;
}

bool SpeechMix::takesPrompt() {
    if (!g_mix) return false;
    pthread_mutex_lock(&g_mix->lock);
    const bool ok = g_mix->connected && !g_mix->stopping;
    pthread_mutex_unlock(&g_mix->lock);
    return ok;
}

void SpeechMix::state(bool started, uint32_t rate, uint32_t channels) {
    if (!g_mix) return;
    Mix& m = *g_mix;
    pthread_mutex_lock(&m.lock);
    if (started) {
        if (!rate) rate = 16000;
        if (channels != 2) channels = 1;
        const uint8_t b[5] = {(uint8_t)rate, (uint8_t)(rate >> 8), (uint8_t)(rate >> 16), (uint8_t)(rate >> 24),
                              (uint8_t)channels};
        ++m.counts.prompts;
        m.dropping = !m.connected || m.stopping || !put(m, 'B', b, sizeof(b));
        if (!m.dropping) focusState(true, false);   // at once: the mixer asks for the focus right away
    } else if (!m.dropping) {
        m.dropping = !put(m, 'E', NULL, 0);
    }
    pthread_mutex_unlock(&m.lock);
}

void SpeechMix::frame(const uint8_t* pcm, size_t len) {
    if (!g_mix || !pcm) return;
    Mix& m = *g_mix;
    len &= ~(size_t)1;
    pthread_mutex_lock(&m.lock);
    if (m.dropping) {
        ++m.counts.dropped;
    } else {
        for (size_t at = 0; at < len; at += kRecordMax) {
            const size_t part = len - at < kRecordMax ? len - at : kRecordMax;
            if (!put(m, 'P', pcm + at, part)) {
                printf("[Speech] NBT Manager's mixer is behind: the rest of this prompt dropped\n");
                m.dropping = true;
                ++m.counts.dropped;
                break;
            }
        }
    }
    pthread_mutex_unlock(&m.lock);
}

void SpeechMix::sessionEnded() {
    if (!g_mix) return;
    pthread_mutex_lock(&g_mix->lock);
    if (!g_mix->dropping) put(*g_mix, 'E', NULL, 0);
    g_mix->dropping = true;   // until the next START
    pthread_mutex_unlock(&g_mix->lock);
}

void SpeechMix::stop() {
    if (!g_mix) return;
    Mix& m = *g_mix;
    pthread_mutex_lock(&m.lock);
    m.stopping = true;
    pthread_cond_signal(&m.wake);
    struct timespec ts;
    deadline(&ts, kStopWaitMs);
    while (m.running)
        if (pthread_cond_timedwait(&m.idle, &m.lock, &ts) == ETIMEDOUT) break;
    pthread_mutex_unlock(&m.lock);
}

SpeechMix::Counts SpeechMix::counts() {
    Counts c;
    memset(&c, 0, sizeof(c));
    if (!g_mix) return c;
    pthread_mutex_lock(&g_mix->lock);
    c = g_mix->counts;
    pthread_mutex_unlock(&g_mix->lock);
    return c;
}

} // namespace nbt
