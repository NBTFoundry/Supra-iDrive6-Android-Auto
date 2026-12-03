// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S9.
#ifndef AUDIO_SPEECH_MIX_HPP
#define AUDIO_SPEECH_MIX_HPP

// Android Auto's guidance (ch 8) through NBT Manager's mixer instead of the daemon's own A2I endpoint and nav prompt
// focus: the mixer NBT_AUDIO_MIXER names plays each prompt on the head unit's navigation prompter with that focus, or
// in its mix when the car refuses it, and lowers everything else in the mix meanwhile (the NBT App SDK's
// nbt::app::MixPrompts, "NBTMIXP"). Built with NBT_SPEECH_MIX (and this file's .cpp); used when NBT_SPEECH asks for
// spoken prompts and the mixer takes prompts at start-up (NBT_SPEECH_MIX=0: the daemon's own path). SpeechOut calls in
// at its entries (audio/speech_out.cpp) and then opens no endpoint and builds no focus itself.
//
// The session thread never waits for the mixer: records go into a queue a thread of its own sends; a full queue drops
// the rest of that prompt. A connection that broke is made again at once, then every 5 s; meanwhile takesPrompt() is
// false, so browser mode keeps the guidance in its own mix (which reaches the same mixer).

#include <stddef.h>
#include <stdint.h>

namespace nbt {

class SpeechMix {
public:
    // Start-up: connects to the mixer and starts the sending thread. true = SpeechOut hands everything here.
    static bool init();
    static bool on();
    // Session thread: a prompt starting now reaches the mixer.
    static bool takesPrompt();
    // Session thread: ch 8 START with the declared format (0 = none given: 16000 Hz mono) or STOP.
    static void state(bool started, uint32_t rate, uint32_t channels);
    // Session thread: one ch 8 PCM frame (S16LE, the format given to state()).
    static void frame(const uint8_t* pcm, size_t len);
    // Session ended: a prompt in progress ends.
    static void sessionEnded();
    // Shutdown: what is queued goes out (1 s at most), then the connection closes.
    static void stop();

    // Counters for the log and tests.
    struct Counts {
        unsigned prompts;    // begun
        unsigned dropped;    // frames dropped (queue full, or no connection at the prompt's start)
        unsigned prompter;   // the mixer's outcomes: on the navigation prompter
        unsigned mix;        //   in its mix
        unsigned lost;       //   dropped by the mixer
    };
    static Counts counts();
};

} // namespace nbt

#endif // AUDIO_SPEECH_MIX_HPP
