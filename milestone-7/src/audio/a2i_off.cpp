// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S17 (nbt_manager_only.hpp).
//
// Built in place of audio/a2i_stream.cpp with NBT_MANAGER_ONLY: the daemon opens no A2I endpoint of its own. Its
// sound goes through NBT Manager (the SDK's audio library, the manager's mixer for prompts, the manager's
// microphone), so every A2I stream here fails to open and liba2i_client is not linked.
#include "audio/a2i_stream.hpp"

#include <errno.h>
#include <stdio.h>
#include <string.h>

namespace nbt {

int a2iOpenWithFallback(uint32_t, const A2IStreamConfig& cfg, a2i_client_handle_t* handle, const char** used_endpoint,
                        uint32_t* used_cookie) {
    if (handle) *handle = NULL;
    if (used_endpoint) *used_endpoint = NULL;
    if (used_cookie) *used_cookie = 0;
    printf("[A2I] %s: no A2I endpoint in this build (sound goes through NBT Manager)\n",
           cfg.endpoint ? cfg.endpoint : "?");
    errno = ENOTSUP;
    return -1;
}

A2IPlaybackStream::A2IPlaybackStream(const char* log_name, size_t ring_bytes)
    : name_(log_name), handle_(NULL), used_endpoint_(NULL), used_cookie_(0), ring_(ring_bytes), thread_(),
      thread_valid_(false), stop_(false), running_(false), feed_(false), writes_(0), primed_(0), underruns_(0),
      notify_fail_(0), getbuf_fail_(0), write_fail_(0) {
    memset(&cfg_, 0, sizeof(cfg_));
}

A2IPlaybackStream::~A2IPlaybackStream() {}

bool A2IPlaybackStream::open(const A2IStreamConfig& cfg) {
    cfg_ = cfg;
    return a2iOpenWithFallback(0, cfg, &handle_, &used_endpoint_, &used_cookie_) == 0;
}

bool A2IPlaybackStream::start(bool, bool) { return false; }
void A2IPlaybackStream::stop() { ring_.clear(); }
void A2IPlaybackStream::write(const uint8_t*, size_t) {}
void* A2IPlaybackStream::threadStub(void*) { return NULL; }
void A2IPlaybackStream::workerLoop() {}

A2ICaptureStream::A2ICaptureStream(const char* log_name)
    : name_(log_name), handle_(NULL), used_endpoint_(NULL), used_cookie_(0), thread_(), thread_valid_(false),
      stop_(false), running_(false), started_(false), cb_(NULL), cb_user_(NULL), chunks_(0) {
    memset(&cfg_, 0, sizeof(cfg_));
}

A2ICaptureStream::~A2ICaptureStream() {}

bool A2ICaptureStream::open(const A2IStreamConfig& cfg) {
    cfg_ = cfg;
    return a2iOpenWithFallback(1, cfg, &handle_, &used_endpoint_, &used_cookie_) == 0;
}

bool A2ICaptureStream::start(A2ICaptureCallback, void*) { return false; }
void A2ICaptureStream::stop() {}
void* A2ICaptureStream::threadStub(void*) { return NULL; }
void A2ICaptureStream::workerLoop() {}

}  // namespace nbt
