// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S7.
#include "video_sdk.hpp"

#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "nbt_env.hpp"

namespace nbt {

SdkVideo::SdkVideo() : lost_(false), surface_(0), width_(0), height_(0) {
    group_[0] = 0;
    pthread_mutex_init(&lock_, NULL);
}

SdkVideo::~SdkVideo() {
    close();
    pthread_mutex_destroy(&lock_);
}

bool SdkVideo::wanted() {
#ifdef NBT_MANAGER_ONLY
    return true;   // the SDK's decoder only (nbt_manager_only.hpp): NBT_VIDEO_DECODER=aad is not offered
#else
    const char* e = getenv("NBT_VIDEO_DECODER");
    return !(e && strcmp(e, "aad") == 0);
#endif
}

bool SdkVideo::isOpen() {
    pthread_mutex_lock(&lock_);
    const bool open = decoder_.is_open();
    pthread_mutex_unlock(&lock_);
    return open;
}

bool SdkVideo::lost() {
    pthread_mutex_lock(&lock_);
    const bool lost = lost_;
    pthread_mutex_unlock(&lock_);
    return lost;
}

// lock_ held. The video manager's own decoder takes the canvas the phone is asked for at the rate it declares, and
// covers the window with it from the top left (car_config.hpp, mmrDstWidth/Height): the SDK's kVideoCover.
bool SdkVideo::openLocked() {
    if (decoder_.is_open()) return true;
    const app::VideoStream stream = {videoCanvasWidth(), videoCanvasHeight(), static_cast<int>(videoDecoderFps())};
    const app::VideoPlacement where = {surface_, width_, height_, app::kVideoCover, group_};
    const bool ok = decoder_.open(stream, where);
    lost_ = !ok;   // tried again from the main loop
    if (ok) {
        printf("[SdkVideo] decoder open: the %dx%d canvas at %d fps covering the %dx%d window of group %s on surface "
               "%d\n", stream.width, stream.height, stream.fps, width_, height_, group_, surface_);
    } else {
        printf("[SdkVideo] the SDK's decoder did not open: no picture until it does (NBT_VIDEO_DECODER=aad: "
               "NBT-AAD's own decoder)\n");
    }
    return ok;
}

bool SdkVideo::open(int surface, int width, int height, const char* group) {
    if (!group || strlen(group) >= sizeof(group_)) return false;
    const char* native = getenv("NBT_VID_NATIVE");
    if (native && native[0] == '1') printf("[SdkVideo] NBT_VID_NATIVE is not used with the SDK's decoder\n");
    pthread_mutex_lock(&lock_);
    surface_ = surface;
    width_ = width;
    height_ = height;
    memcpy(group_, group, strlen(group) + 1);
    const bool ok = openLocked();
    pthread_mutex_unlock(&lock_);
    return ok;
}

bool SdkVideo::reopen() {
    pthread_mutex_lock(&lock_);
    const bool ok = lost_ && group_[0] && openLocked();
    pthread_mutex_unlock(&lock_);
    return ok;
}

void SdkVideo::close() {
    pthread_mutex_lock(&lock_);
    decoder_.close();
    lost_ = false;
    pthread_mutex_unlock(&lock_);
}

bool SdkVideo::config(const uint8_t* data, size_t length) {
    pthread_mutex_lock(&lock_);
    const bool ok = decoder_.set_parameter_sets(data, length);   // kept for open() while closed
    pthread_mutex_unlock(&lock_);
    return ok;
}

SdkVideo::Frame SdkVideo::frame(const uint8_t* au, size_t size, bool* waiting) {
    Frame f = kClosed;
    pthread_mutex_lock(&lock_);
    if (decoder_.is_open()) {
        // Live: each picture shown as soon as it is decoded (no time stamp).
        const app::VideoDecoder::Result r = decoder_.decode(au, size);
        f = r == app::VideoDecoder::kDecoded ? kTaken : r == app::VideoDecoder::kFailed ? kClosed : kDropped;
        if (r == app::VideoDecoder::kFailed) {
            lost_ = true;
            printf("[SdkVideo] the decoder's pipeline went away: opened again from the main loop\n");
        }
    }
    *waiting = decoder_.wants_keyframe();
    pthread_mutex_unlock(&lock_);
    return f;
}

void SdkVideo::restart() {
    pthread_mutex_lock(&lock_);
    decoder_.resync();
    pthread_mutex_unlock(&lock_);
}

} // namespace nbt

#ifndef NBT_SDK_VIDEO_HOST_TEST
#include "video_manager.hpp"

namespace nbt {
namespace {

pthread_once_t g_once = PTHREAD_ONCE_INIT;
SdkVideo* g_sdk = NULL;   // the process's one, as the video manager; never freed
bool g_active = false;
uint32_t g_retryMs = 0;   // main loop: the next try at a lost pipeline
const uint32_t kRetryMs = 2000;

void makeOnce() {
    g_sdk = SdkVideo::wanted() ? new (std::nothrow) SdkVideo() : NULL;
    g_active = g_sdk != NULL;
#ifdef NBT_MANAGER_ONLY
    if (!g_active) abort();   // only the SDK's decoder exists in this build
#endif
    printf("[SdkVideo] video decoder: %s\n",
           g_active ? "the NBT App SDK's (NBT_VIDEO_DECODER=aad: NBT-AAD's own)" : "NBT-AAD's own (NBT_VIDEO_DECODER=aad)");
}

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint32_t>(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

} // namespace

void SdkVideoHooks::newWindow(VideoManager& v) {
    v.frames_in_gen_ = 0;
    ++v.decoder_gen_;
}

void SdkVideoHooks::make() {
    pthread_once(&g_once, makeOnce);
}

#ifndef NBT_MANAGER_ONLY
bool SdkVideoHooks::active() {
    make();
    return g_active;
}
#endif

bool SdkVideoHooks::open(VideoManager& v) {
    if (!active()) return false;
    if (!v.window_ready_) {
        printf("[SdkVideo] no window yet: no decoder\n");
        return false;
    }
    if (g_sdk->isOpen()) return true;
    const bool ok = g_sdk->open(VideoManager::aaSurface(), static_cast<int>(v.sink_.config.width),
                                static_cast<int>(v.sink_.config.height), v.grp_name_.c_str());
    if (ok) newWindow(v);
    return ok;
}

bool SdkVideoHooks::prepare(VideoManager& v) {
    pthread_mutex_lock(&v.decoder_mutex_);
    const bool ok = open(v);
    pthread_mutex_unlock(&v.decoder_mutex_);
    return ok;
}

void SdkVideoHooks::close() {
    if (active()) g_sdk->close();
}

void SdkVideoHooks::restart() {
    if (active()) g_sdk->restart();
}

bool SdkVideoHooks::config(const uint8_t* data, size_t length) {
    return active() && g_sdk->config(data, length);
}

bool SdkVideoHooks::frame(VideoManager& v, std::vector<uint8_t>& frame_data, size_t offset, size_t length) {
    if (!active()) return false;
    bool waiting = false;
    const SdkVideo::Frame f = g_sdk->frame(&frame_data[offset], length, &waiting);
    frame_data.clear();
    if (f == SdkVideo::kTaken) ++v.frames_in_gen_;
    // The main loop asks the phone for a keyframe (keyframe_ask.hpp) while the decoder waits for one.
    pthread_mutex_lock(&v.queue_mutex_);
    v.idr_wanted_ = waiting;
    pthread_mutex_unlock(&v.queue_mutex_);
    return f != SdkVideo::kClosed;
}

void SdkVideoHooks::service(VideoManager& v) {
    if (!active() || !g_sdk->lost()) return;
    const uint32_t now = nowMs();
    if (g_retryMs && static_cast<int32_t>(now - g_retryMs) < 0) return;
    g_retryMs = now + kRetryMs;
    if (g_sdk->reopen()) newWindow(v);
}

} // namespace nbt
#endif
