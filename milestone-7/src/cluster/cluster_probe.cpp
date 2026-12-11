// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: a test-only probe, never released.
#include "cluster/cluster_probe.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <string>
#include <vector>

#include "cluster/j29_display.hpp"

namespace nbt {
namespace kombinav {

namespace {

enum Kind { kStatic, kText, kDist, kClear };

struct Step {
    Kind kind;
    int dir;            // the KOMBI direction enum: 0 no arrow, 1 straight on
    const char* dist;   // kStatic: the distance text ("" = none)
    double rate;        // kText, kDist: updates a second
    double secs;
    const char* name;
};

const double kCountS = 12.0;   // kText, kDist: counting, then the last count until the step ends
const double kLinkWaitS = 2.0;
const int kLoggedFailures = 3;  // per step

const Step kSteps[] = {
    {kStatic, 0, "", 0, 20, "P1 no arrow"},
    {kStatic, 0, "3500", 0, 20, "P2 3500 no arrow"},
    {kStatic, 1, "3500", 0, 20, "P3 3500 arrow"},
    {kText, 0, "", 1, 16, "P4"},
    {kText, 0, "", 2, 16, "P4"},
    {kText, 0, "", 5, 16, "P4"},
    {kText, 0, "", 10, 16, "P4"},
    {kDist, 1, "", 1, 16, "P5"},
    {kDist, 1, "", 2, 16, "P5"},
    {kDist, 1, "", 5, 16, "P5"},
    {kDist, 1, "", 10, 16, "P5"},
    {kClear, 0, "", 0, 10, "P6 cleared"},
};
const size_t kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);

double clockS() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

struct Probe {
    bool begun;
    bool said_other;
    int cycle;
    size_t step;
    double t0;           // the step's start
    bool opened;         // the step's first send went
    bool ended;          // kText, kDist: the last count is up
    bool up;             // our panel is on the KOMBI (a graph went through since the last clear or yield)
    int sent, refused, failed, late;
    size_t frames;
    double next_due, ms_sum, ms_max, wait_until;
};

Probe g_probe;

const char* resultName(KombiClient::Result r) {
    return r == KombiClient::kOk ? "OK" : r == KombiClient::kRejected ? "REFUSED" : "LINK FAILED";
}

std::string stepLabel(const Step& s) {
    if (s.kind != kText && s.kind != kDist) return s.name;
    char b[24];
    snprintf(b, sizeof(b), "%s %g/s", s.name, s.rate);
    return b;
}

} // namespace

class ClusterProbe {
public:
    static KombiClient::Result send(J29Display& d, const std::vector<Frame>& frames, double* ms, std::string* detail) {
        const double t = clockS();
        KombiClient::Result r = d.link_.send(d.link_.user, frames, detail);
        d.sent_any_ = true;
        *ms = (clockS() - t) * 1000.0;
        return r;
    }

    // The panel: the road-name line, the arrow and the distance text (the template's unit), in place on our panel,
    // else as a full graph. A refused in-place update gets one full graph at once.
    static KombiClient::Result panel(J29Display& d, int dir, const std::string& road, const std::string& dist,
                                     double* ms, size_t* nframes, bool* full, std::string* detail) {
        Probe& p = g_probe;
        d.idle_dist_ = dist;
        std::vector<Frame> frames;
        *full = !(p.up && d.sent_any_ && d.inplace_ok_ && d.s_.inplace > 0);
        if (!d.idleFrames(dir, -1, road, !*full, frames)) {
            *detail = "the graph template has an unexpected layout";
            return KombiClient::kRejected;
        }
        KombiClient::Result r = send(d, frames, ms, detail);
        *nframes = frames.size();
        if (r == KombiClient::kRejected && !*full) {
            printf("[ClusterProbe] the KOMBI refused an in-place update (%s): a full graph\n", detail->c_str());
            ++p.refused;
            double more = 0;
            *full = true;
            if (!d.idleFrames(dir, -1, road, false, frames)) return KombiClient::kRejected;
            r = send(d, frames, &more, detail);
            *ms += more;
            *nframes = frames.size();
        }
        p.up = r == KombiClient::kOk;
        return r;
    }

    static void counted(KombiClient::Result r, double ms, size_t nframes, const std::string& detail) {
        Probe& p = g_probe;
        if (r == KombiClient::kOk) {
            ++p.sent;
            p.ms_sum += ms;
            if (ms > p.ms_max) p.ms_max = ms;
            p.frames = nframes;
            return;
        }
        if (r == KombiClient::kRejected) ++p.refused;
        else ++p.failed;
        if (p.refused + p.failed <= kLoggedFailures)
            printf("[ClusterProbe] %s: %s after %.0f ms: %s\n", stepLabel(kSteps[p.step]).c_str(), resultName(r), ms,
                   detail.c_str());
        if (r == KombiClient::kLink) p.up = false;
    }

    static void summary(const Step& s, double now) {
        Probe& p = g_probe;
        const int planned = (int)(s.rate * kCountS + 0.5);
        printf("[ClusterProbe] cycle %d %s (%s): %d of %d updates sent in %.1f s (%.1f/s), %d late, %d refused, "
               "%d failed, %u frame(s) each, send avg %.0f ms max %.0f ms\n", p.cycle, stepLabel(s).c_str(),
               s.kind == kText ? "road-name line, in-place maneuver" : "distance frame", p.sent, planned,
               now - p.t0, p.sent / kCountS, p.late, p.refused, p.failed, (unsigned)p.frames,
               p.sent ? p.ms_sum / p.sent : 0.0, p.ms_max);
    }

    static void begin(size_t step, double now) {
        Probe& p = g_probe;
        p.step = step;
        p.t0 = now;
        p.opened = p.ended = false;
        p.sent = p.refused = p.failed = p.late = 0;
        p.frames = 0;
        p.ms_sum = p.ms_max = 0;
        p.next_due = now;
        p.wait_until = 0;
        if (step == 0) {
            ++p.cycle;
            printf("[ClusterProbe] cycle %d: P1-P6, %.0f s\n", p.cycle, cycleS());
        }
    }

    static double cycleS() {
        double t = 0;
        for (size_t i = 0; i < kStepCount; ++i) t += kSteps[i].secs;
        return t;
    }

    static void run(J29Display& d, double now) {
        Probe& p = g_probe;
        if (!p.begun) {
            p.begun = true;
            printf("[ClusterProbe] ON (NBT_CLUSTER_PROBE=1): steps P1-P6 on the KOMBI's guidance panel, %.0f s a "
                   "cycle, no phone needed; an iDrive route still wins\n", cycleS());
            begin(0, now);
        }
        while (now - p.t0 >= kSteps[p.step].secs) {
            const Step& s = kSteps[p.step];
            if ((s.kind == kText || s.kind == kDist) && !p.ended) summary(s, now);
            begin((p.step + 1) % kStepCount, p.t0 + s.secs > now - 1 ? p.t0 + s.secs : now);
        }
        if (!d.sent_any_) p.up = false;   // the worker yielded to an iDrive route, or cleared
        if (now < p.wait_until) return;
        const Step& s = kSteps[p.step];
        const std::string label = stepLabel(s);
        std::string detail;
        double ms = 0;
        size_t n = 0;
        bool full = false;
        KombiClient::Result r;

        if (s.kind == kClear) {
            if (p.opened) return;
            p.opened = true;
            const double t = clockS();
            const bool ok = d.sent_any_ ? d.clear(&detail) : true;
            d.forget();
            p.up = false;
            printf("[ClusterProbe] cycle %d %s: cancel %s in %.0f ms%s%s\n", p.cycle, label.c_str(),
                   ok ? "OK" : "FAILED", (clockS() - t) * 1000.0, ok ? "" : ": ", ok ? "" : detail.c_str());
            return;
        }
        if (s.kind == kStatic) {
            if (p.opened && p.up) return;
            r = panel(d, s.dir, label, s.dist, &ms, &n, &full, &detail);
            p.opened = true;
            printf("[ClusterProbe] cycle %d %s: arrow %d, distance '%s' (the template's unit byte, 05 = ft), %s %u frame(s) %s "
                   "in %.0f ms%s%s\n", p.cycle, label.c_str(), s.dir, s.dist, full ? "full graph" : "in-place",
                   (unsigned)n, resultName(r), ms, r == KombiClient::kOk ? "" : ": ",
                   r == KombiClient::kOk ? "" : detail.c_str());
            if (r != KombiClient::kOk) p.wait_until = now + kLinkWaitS;
            return;
        }

        // kText, kDist: count for kCountS, then the last count stays up until the step ends.
        char road[32], dist[12];
        if (now - p.t0 >= kCountS) {
            if (p.ended) return;
            p.ended = true;
            snprintf(road, sizeof(road), "%s end %d", label.c_str(), p.sent);
            snprintf(dist, sizeof(dist), "%d", p.sent);
            r = panel(d, s.dir, road, s.kind == kDist ? std::string(dist) : std::string(), &ms, &n, &full, &detail);
            summary(s, now);
            return;
        }
        if (s.kind == kDist && !p.opened) {   // the step's label, distance 0, then the distance alone counts
            r = panel(d, s.dir, label, "0", &ms, &n, &full, &detail);
            if (r != KombiClient::kOk) {
                counted(r, ms, n, detail);
                p.wait_until = now + kLinkWaitS;
                return;
            }
            p.opened = true;
            p.next_due = now;   // the count starts on the next tick
            return;
        }
        if (now < p.next_due) return;
        const int value = p.sent + 1;
        if (s.kind == kText || !p.up) {
            snprintf(road, sizeof(road), "%s %d", label.c_str(), value);
            snprintf(dist, sizeof(dist), "%d", value);
            r = panel(d, s.dir, s.kind == kText ? std::string(road) : label, s.kind == kDist ? std::string(dist) : std::string(),
                      &ms, &n, &full, &detail);
        } else {
            std::vector<Frame> frames;
            snprintf(dist, sizeof(dist), "%d", value);
            if (!d.g_.distance(dist, -1, frames)) {
                detail = "the distance template has an unexpected layout";
                r = KombiClient::kRejected;
            } else {
                r = send(d, frames, &ms, &detail);
                n = frames.size();
            }
        }
        p.opened = true;
        counted(r, ms, n, detail);
        if (r == KombiClient::kLink) p.wait_until = now + kLinkWaitS;
        p.next_due += 1.0 / s.rate;
        if (p.next_due < now) {   // behind: the next one at once, never a burst
            p.next_due = now;
            ++p.late;
        }
    }
};

bool ClusterProbeHooks::active() {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("NBT_CLUSTER_PROBE");
        on = e && !strcmp(e, "1") ? 1 : 0;
    }
    return on == 1;
}

bool ClusterProbeHooks::tick(ClusterDisplay* display, bool j29, double now) {
    if (!active() || !display) return false;
    if (!j29) {
        if (!g_probe.said_other)
            printf("[ClusterProbe] the probe drives the KOMBI's guidance panel (j29) only; this cluster is %s: off\n",
                   display->name());
        g_probe.said_other = true;
        return false;
    }
    ClusterProbe::run(*static_cast<J29Display*>(display), now);
    return true;
}

} // namespace kombinav
} // namespace nbt
