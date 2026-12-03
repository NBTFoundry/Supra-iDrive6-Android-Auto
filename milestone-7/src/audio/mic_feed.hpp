// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S10.
#ifndef AUDIO_MIC_FEED_HPP
#define AUDIO_MIC_FEED_HPP

// The car's microphone through NBT Manager instead of the daemon's own A2I capture: capability `mic` (bridge 1.16),
// NBT_MIC_FD naming a datagram socket on which the daemon asks for the microphone and receives it (16 kHz mono
// S16LE, the uplink MicUplink records) while Android Auto is on screen, read with the NBT App SDK's
// nbt::mic::Input on a thread of its own. Built with NBT_MIC_FEED (and this file's .cpp); MicUplink calls in at
// start() and stop() (audio/mic_uplink.{hpp,cpp}) and opens no endpoint when it is used. Without the variable: the
// car's microphone directly, as before. A2I audio mode keeps its own capture.

#include <stddef.h>
#include <stdint.h>

namespace nbt {

class MicFeed {
public:
    // MicDataCallback's type (audio/mic_uplink.hpp, which includes this file).
    typedef void (*Callback)(const uint8_t* pcm_data, size_t size, void* user_data);
    // Asks for the microphone; its samples reach `cb` from the feed's thread. false without NBT_MIC_FD.
    static bool start(Callback cb, void* user);
    // Lets it go. false when the feed is not in use.
    static bool stop();
    // NBT_MIC_FD names an open descriptor (looked at once).
    static bool available();
};

} // namespace nbt

#endif // AUDIO_MIC_FEED_HPP
