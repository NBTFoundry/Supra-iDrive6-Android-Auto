// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S23.
//
// NBT_AUDIO_ROUTE_SDK: audio/audio_route.cpp's audioconn runs through the NBT App SDK (nbt::app::AudioRoute): the
// binary the SDK finds (NBT_AUDIOCONN, else the head unit's), started without a shell and without LD_PRELOAD, 5 s at
// most. The jobs, their order, retries and cancellation stay the route's.
#ifndef NBT_AUDIO_ROUTE_SDK_HPP
#define NBT_AUDIO_ROUTE_SDK_HPP

#include <string>

namespace nbt {
namespace audiosdk {

// The SDK's audioconn into `path`: false when there is none. NBT_AUDIOCONN_SUFFIX (`suffix`) is not passed on: the
// SDK runs audioconn without a shell, so it is cleared, with a log line when it was set.
bool configure(std::string& path, std::string& suffix);

// `command` as the route builds it, "<path> -<op>[ 0x<n>[ 0x<n>]] 2>&1", run by the SDK: audioconn's exit status, or
// -1 when it did not start, did not end within 5 s or the command does not have that form. Its first `maxLines`
// output lines go to the log as the route's own do.
int run(const std::string& command, int maxLines);

// The parts of such a command; false when it does not have that form. Exposed for tests.
bool parse(const std::string& command, std::string& path, char& op, unsigned* args, int& count);

}  // namespace audiosdk
}  // namespace nbt

#endif
