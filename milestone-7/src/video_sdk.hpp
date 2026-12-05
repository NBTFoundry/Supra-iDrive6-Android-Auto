// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S7.
#ifndef VIDEO_SDK_HPP
#define VIDEO_SDK_HPP

// The NBT App SDK's video decoder (nbt/app/video_decoder.hpp) in place of the video manager's own mm-renderer
// context. Built with NBT_SDK_VIDEO (and this file's .cpp, linked with the SDK's library); NBT_VIDEO_DECODER=aad
// keeps the video manager's own decoder.
//
// The video manager keeps its window, its window group, the volume pill and the visibility; the SDK's pipeline
// writes the pictures into that group, scaled as the video manager's own decoder scales them (the phone's canvas
// covers the window, the right and bottom margins cut). Its input is a push channel of this process: CarPlay's
// context and its mdev are never touched, so there is nothing to hand back to CarPlay. The video manager calls in at
// a few places (video_manager.cpp: createDecoder, stop, endSession, postCodecConfig, postVideoFrame,
// serviceAaSurface).

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <vector>

#include "nbt/app/video_decoder.hpp"

namespace nbt {

class VideoManager;

// The decoder for one window, apart from the video manager (host-tested: nf-android-auto tests/sdk_video_test.cpp).
// The session thread hands it the stream; the main thread opens and closes it.
class SdkVideo {
public:
    SdkVideo();
    ~SdkVideo();

    // NBT_VIDEO_DECODER is not "aad".
    static bool wanted();

    // The phone's canvas (the video setting) at the decoder's rate, covering the width x height window of `group` on
    // LayerManager surface `surface`. True when open (already, or now).
    bool open(int surface, int width, int height, const char* group);
    bool isOpen();
    void close();
    // The pipeline went away (a frame found it gone) or did not open: the main thread opens it again (true when it
    // did).
    bool lost();
    bool reopen();

    // The phone's SPS/PPS (Annex B).
    bool config(const uint8_t* data, size_t length);
    enum Frame { kTaken, kDropped, kClosed };
    // One access unit (Annex B). `waiting`: the decoder drops pictures until a keyframe (the phone is to be asked).
    Frame frame(const uint8_t* au, size_t size, bool* waiting);
    // The phone starts a new session: nothing before its first keyframe.
    void restart();

private:
    SdkVideo(const SdkVideo&);
    SdkVideo& operator=(const SdkVideo&);
    bool openLocked();

    pthread_mutex_t lock_;
    app::VideoDecoder decoder_;
    bool lost_;
    int surface_, width_, height_;
    char group_[app::kVideoGroupMax + 1];
};

// The video manager's calls (its friend: its window, group and keyframe state). No-ops when !active().
class SdkVideoHooks {
public:
#ifdef NBT_MANAGER_ONLY
    // Seam S17: always the SDK's decoder, a constant so that NBT-AAD's own is left out of the build.
    static bool active() { make(); return true; }
#else
    static bool active();
#endif
    static void make();
    static bool open(VideoManager& v);
    // A phone connected (prepareForSession): the decoder opens on the window, whatever NBT-AAD's own renderer
    // connection (none in the manager-only build, where 0.7.0 so never opened one: a black picture).
    static bool prepare(VideoManager& v);
    static void close();
    static void restart();
    static bool config(const uint8_t* data, size_t length);
    // frame_data is left empty with its capacity, as the video manager's queue leaves it.
    static bool frame(VideoManager& v, std::vector<uint8_t>& frame_data, size_t offset, size_t length);
    static void service(VideoManager& v);

private:
    // A new window of mm-renderer's in the group: the volume pill comes up after it (decoderGeneration()).
    static void newWindow(VideoManager& v);
};

} // namespace nbt

#endif
