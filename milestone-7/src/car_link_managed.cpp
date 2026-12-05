// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seams S18, S19 and S20
// (car_link_managed.hpp).
#include "car_link_managed.hpp"

#ifdef NBT_CAR_LINK_MANAGED

#include <arpa/inet.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include <deque>

#include "cluster/ric_media.hpp"   // riclist::FrameSource
#include "gesture_pdu.hpp"
#include "gesture_sniff.hpp"       // gesture::Runs
#include "nbt/app/spp.hpp"
#include "nbt/app/tap.hpp"
#include "nbt/app/wifi.hpp"
#ifdef NBT_MANAGER_ONLY
#include "nbt_manager_only.hpp"
#endif

namespace nbt {
namespace carlink {

namespace {

pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000));
}

bool given(const char* variable) {
    const char* v = getenv(variable);
    return v && *v;
}

void notGranted(bool* said, const char* part, const char* what) {
#ifdef NBT_MANAGER_ONLY
    managerOnlyOff(said, part, what);
#else
    if (!*said) {
        *said = true;
        printf("[%s] NBT Manager's %s channel did not open\n", part, what);
    }
#endif
}

// Each channel opened once, on first use (under g_mutex: the wireless thread, the status probe and the TCP server
// all ask).
template <class Channel>
Channel* channel(Channel** slot, bool* tried, const char* part, const char* what) {
    pthread_mutex_lock(&g_mutex);
    if (!*tried) {
        *tried = true;
        Channel* c = new Channel();
        if (c->init()) {
            *slot = c;
            printf("[%s] %s through NBT Manager\n", part, what);
        } else {
            delete c;
        }
    }
    Channel* c = *slot;
    pthread_mutex_unlock(&g_mutex);
    if (!c) {
        static bool said = false;
        notGranted(&said, part, what);
    }
    return c;
}

// --- S18 ---

app::Wifi* g_wifi = NULL;
bool g_wifiTried = false;

app::Wifi* wifi() { return channel(&g_wifi, &g_wifiTried, "Wireless", "the car's Wi-Fi (wifi)"); }

std::string macText(const uint8_t* b) {
    static const uint8_t zero[6] = {0, 0, 0, 0, 0, 0};
    if (!memcmp(b, zero, 6)) return std::string();
    char text[18];
    snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X", b[0], b[1], b[2], b[3], b[4], b[5]);
    return text;
}

void clearAp(nbt_wifi_ap* a) {
    volatile uint8_t* p = reinterpret_cast<volatile uint8_t*>(a);
    for (size_t i = 0; i < sizeof(*a); ++i) p[i] = 0;
}

// One answer from the manager; false (and `a` cleared) without one.
bool ask(bool direct, nbt_wifi_ap* a) {
    app::Wifi* w = wifi();
    if (w && w->ask(direct ? NBT_WIFI_DIRECT : NBT_WIFI_HOTSPOT, a, 2000)) return true;
    if (w) {
        static int logged = 0;
        if (logged++ < 3) printf("[Wireless] NBT Manager did not answer for the %s (%s)\n",
                                 direct ? "Wi-Fi Direct group" : "CarPlay hotspot", strerror(errno));
    }
    clearAp(a);
    return false;
}

}  // namespace

#ifndef NBT_MANAGER_ONLY
bool wifiManaged() { return given("NBT_WIFI_FD"); }
bool sppManaged() { return given("NBT_SPP_FD"); }
bool tapManaged() { return given("NBT_TAP_FD"); }
#endif

void wifiAps(bool direct, std::vector<ApInfo>* out) {
    out->clear();
    nbt_wifi_ap a;
    if (!ask(direct, &a)) return;
    // Said when it changes, never the passphrases.
    static std::string shown[2];
    char line[160];
    snprintf(line, sizeof(line), "%s on %s, name %s, %u passphrase(s)", a.up ? "up" : "down", a.ifname,
             a.ssid[0] ? "known" : "unknown", (unsigned)a.passes);
    if (shown[direct] != line) {
        shown[direct] = line;
        printf("[Wireless] NBT Manager: %s %s\n", direct ? "Wi-Fi Direct" : "CarPlay hotspot", line);
    }
    if (a.ssid[0]) {
        char ip[INET_ADDRSTRLEN] = "";
        if (a.up) inet_ntop(AF_INET, a.ip, ip, sizeof(ip));
        for (unsigned i = 0; i < a.passes; ++i) {
            ApInfo ap;
            ap.ssid = a.ssid;
            ap.key = a.pass[i];
            ap.bssid = macText(a.bssid);
            ap.ip = ip;
            out->push_back(ap);
        }
    }
    clearAp(&a);
}

bool wifiKnown(bool direct, bool hotspot) {
    std::vector<ApInfo> aps;
    if (direct) wifiAps(true, &aps);
    if (hotspot && aps.empty()) wifiAps(false, &aps);
    for (size_t i = 0; i < aps.size(); ++i) aps[i].key.assign(aps[i].key.size(), '\0');
    return !aps.empty();
}

bool interfaceIpv4(const char* ifname, std::string& ip) {
    ip.clear();
    if (!ifname) return false;
    for (int direct = 0; direct < 2; ++direct) {
        nbt_wifi_ap a;
        if (!ask(direct != 0, &a)) continue;
        const bool match = !strcmp(a.ifname, ifname);
        if (match && a.up) {
            char text[INET_ADDRSTRLEN];
            if (inet_ntop(AF_INET, a.ip, text, sizeof(text))) ip = text;
        }
        clearAp(&a);
        if (match) return !ip.empty();
    }
    return false;
}

bool interfaceHasAddress(const char* ifname, std::string* why) {
    std::string ip;
    const bool up = interfaceIpv4(ifname ? ifname : "wfd0", ip);
    if (why) *why = up ? "NBT Manager: " + ip : std::string("NBT Manager: no address");
    return up;
}

void logNoNetwork(bool direct, int recheckSec) {
    printf("[Wireless] NBT Manager knows no %s network: wireless Android Auto is unavailable, Bluetooth links are "
           "left alone; checking again every %d s\n", direct ? "Wi-Fi Direct" : "CarPlay hotspot", recheckSec);
}

// --- S19 ---

namespace {

app::Spp* g_spp = NULL;
bool g_sppTried = false;
volatile int g_present = 0;

app::Spp* spp() { return channel(&g_spp, &g_sppTried, "Wireless", "the Bluetooth serial links (spp)"); }

}  // namespace

void sppScan() {
    app::Spp* s = spp();
    const int present = s ? s->list(1000) : -1;
    g_present = present < 0 ? 0 : present;
}

bool sppPresent(int node) { return node >= 0 && node < 8 && ((g_present >> node) & 1); }

int sppOpen(int node) {
    app::Spp* s = spp();
    if (!s) {
        errno = ENOENT;
        return -1;
    }
    return s->open((unsigned)node, 2000);
}

int sppOpenPath(const char* path) {
    int node = -1;
    if (!path || sscanf(path, "/dev/btspp%d", &node) != 1 || node < 0 || node > 7) {
        errno = EINVAL;
        return -1;
    }
    return sppOpen(node);
}

// --- S20 ---

namespace {

class KombiTapSource;

struct TapSinks {
    void (*gesture)(int id, void* user);
    void* gestureUser;
    gesture::Runs runs;
    unsigned long datagrams, pdus, gestures;
    unsigned lines;
    KombiTapSource* kombi;
};
TapSinks g_sinks = TapSinks();
app::Tap* g_tap = NULL;
bool g_tapTried = false;

void onState(unsigned rule, bool on, void*) {
    printf("[Tap] NBT Manager: rule %u %s\n", rule,
           on ? "watched" : "off (its interface is missing or cannot be watched)");
}

void onDatagram(unsigned, const uint8_t*, uint16_t, const uint8_t* body, size_t size, void*) {
    pthread_mutex_lock(&g_mutex);
    void (*fn)(int, void*) = g_sinks.gesture;
    void* user = g_sinks.gestureUser;
    int ids[4];
    int n = 0;
    if (fn) {
        if (++g_sinks.datagrams == 1)
            printf("[Gesture] first datagram from the gesture camera (%u bytes): the copies from NBT Manager work\n",
                   (unsigned)size);
        CamPdu cp[4];
        const int np = splitCameraPdus(body, size, cp, 4);
        for (int q = 0; q < np; ++q) {
            ++g_sinks.pdus;
            if (!isGesturePdu(cp[q])) continue;
            const int id = cp[q].body[0];
            if (!g_sinks.runs.fresh(id, nowMs())) continue;
            ++g_sinks.gestures;
            if (++g_sinks.lines <= 200)
                printf("[Gesture] %s (id %d), gesture #%lu\n", gestureName((unsigned)id), id, g_sinks.gestures);
            ids[n++] = id;
        }
    }
    pthread_mutex_unlock(&g_mutex);
    for (int i = 0; i < n; ++i) fn(ids[i], user);
}

void onFrame(unsigned, const uint8_t* data, size_t size, void*);

app::Tap* tap() {
    pthread_mutex_lock(&g_mutex);
    if (!g_tapTried) {
        g_tapTried = true;
        app::Tap::Handlers h;
        memset(&h, 0, sizeof(h));
        h.state = onState;
        h.datagram = onDatagram;
        h.frame = onFrame;
        app::Tap* t = new app::Tap();
        if (t->init(h)) {
            g_tap = t;
            printf("[Tap] the gesture camera and the KOMBI's track list through NBT Manager (tap)\n");
        } else {
            delete t;
        }
    }
    app::Tap* t = g_tap;
    pthread_mutex_unlock(&g_mutex);
    if (!t) {
        static bool said = false;
        notGranted(&said, "Tap", "copies of the car's traffic (tap)");
    }
    return t;
}

// iDrive's frames to the KOMBI, queued by the tap's thread for KombiMedia's worker.
class KombiTapSource : public riclist::FrameSource {
public:
    KombiTapSource() : open_(false), frames_(0), dropped_(0) { pthread_cond_init(&ready_, NULL); }
    virtual ~KombiTapSource() {
        close();
        pthread_cond_destroy(&ready_);
    }
    virtual bool open(std::string* why) {
        if (!tap()) {
            if (why) *why = "NBT Manager did not grant tap";
            return false;
        }
        pthread_mutex_lock(&g_mutex);
        g_sinks.kombi = this;
        open_ = true;
        pthread_mutex_unlock(&g_mutex);
        return true;
    }
    virtual int read(std::vector<riclist::Bytes>* frames) {
        pthread_mutex_lock(&g_mutex);
        if (queue_.empty() && open_) {
            struct timeval now;
            gettimeofday(&now, NULL);
            struct timespec until;
            until.tv_sec = now.tv_sec;
            until.tv_nsec = (long)now.tv_usec * 1000 + 200000000L;
            if (until.tv_nsec >= 1000000000L) {
                until.tv_sec += 1;
                until.tv_nsec -= 1000000000L;
            }
            pthread_cond_timedwait(&ready_, &g_mutex, &until);
        }
        const int n = (int)queue_.size();
        while (!queue_.empty()) {
            frames->push_back(riclist::Bytes());
            frames->back().swap(queue_.front());
            queue_.pop_front();
        }
        const bool open = open_;
        pthread_mutex_unlock(&g_mutex);
        return open ? n : -1;
    }
    virtual void close() {
        pthread_mutex_lock(&g_mutex);
        if (g_sinks.kombi == this) g_sinks.kombi = NULL;
        open_ = false;
        queue_.clear();
        pthread_cond_broadcast(&ready_);
        pthread_mutex_unlock(&g_mutex);
    }
    virtual void logStats() {
        printf("[KombiMedia] copies from NBT Manager: %lu frames, %lu dropped (the worker was behind)\n", frames_,
               dropped_);
    }
    // Under g_mutex.
    void push(const uint8_t* data, size_t size) {
        if (!open_) return;
        ++frames_;
        if (queue_.size() >= kQueueMax) {
            queue_.pop_front();
            ++dropped_;
        }
        queue_.push_back(riclist::Bytes(data, data + size));
        pthread_cond_signal(&ready_);
    }

private:
    static const size_t kQueueMax = 256;
    bool open_;
    unsigned long frames_, dropped_;
    std::deque<riclist::Bytes> queue_;
    pthread_cond_t ready_;
};

void onFrame(unsigned, const uint8_t* data, size_t size, void*) {
    pthread_mutex_lock(&g_mutex);
    if (g_sinks.kombi) g_sinks.kombi->push(data, size);
    pthread_mutex_unlock(&g_mutex);
}

}  // namespace

bool gestureStart(void (*fn)(int id, void* user), void* user) {
    if (!tap()) return false;
    pthread_mutex_lock(&g_mutex);
    g_sinks.gesture = fn;
    g_sinks.gestureUser = user;
    pthread_mutex_unlock(&g_mutex);
    printf("[Gesture] watching the gesture camera's copies from NBT Manager (UDP %d): iDrive still gets every "
           "gesture\n", (int)gesture::kCameraPort);
    return true;
}

void gestureStop() {
    pthread_mutex_lock(&g_mutex);
    const bool was = g_sinks.gesture != NULL;
    g_sinks.gesture = NULL;
    g_sinks.gestureUser = NULL;
    const unsigned long datagrams = g_sinks.datagrams, pdus = g_sinks.pdus, gestures = g_sinks.gestures;
    pthread_mutex_unlock(&g_mutex);
    if (was) printf("[Gesture] capture stopped (%lu datagrams, %lu PDUs, %lu gestures)\n", datagrams, pdus, gestures);
}

riclist::FrameSource* kombiSource() { return tap() ? new KombiTapSource() : NULL; }

}  // namespace carlink
}  // namespace nbt

#endif  // NBT_CAR_LINK_MANAGED
