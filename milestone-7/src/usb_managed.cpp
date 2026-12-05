// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S16 (usb_managed.hpp).
#ifdef NBT_USB_MANAGED

#include "usb_managed.hpp"
#include "usb_aoap.hpp"
#include "usb_direct.hpp"

#include "nbt/app/accessory.hpp"
#ifdef NBT_MANAGER_ONLY
#include "nbt_manager_only.hpp"
#endif

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {

namespace {

// The manager answers in order: an open or a reset may wait behind a switch's USB requests (1 s each).
const int kHelloMs = 5000;
const int kSwitchMs = 15000;
const int kOpenMs = 10000;
const int kResetMs = 15000;
const int kCloseMs = 5000;

struct Managed {
    UsbDirectLink* link;
    bool (*cb)(const uint8_t* data, size_t n, void* user);
    void* user;
};

pthread_once_t g_once = PTHREAD_ONCE_INIT;
bool g_managed = false;
app::Accessory* g_accessory = NULL;   // the process's channel, kept until it ends
pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
Managed g_links[NBT_ACCESSORY_LINKS];   // by the manager's link number
int g_last_switch_error = 0;            // switchPhones logs changes only

void setup() {
    const char* fd = getenv("NBT_ACCESSORY_FD");
    g_managed = fd && *fd;
    if (!g_managed) return;
    g_accessory = new app::Accessory();
    if (g_accessory->init()) {
        aoap::usbLog("[UsbManaged] phones on USB through NBT Manager (fd %s)\n", fd);
    } else {
        aoap::usbLog("[UsbManaged] NBT_ACCESSORY_FD=%s is not a channel: no phone on USB\n", fd);
        delete g_accessory;
        g_accessory = NULL;
    }
}

int numberOf(const UsbDirectLink* link) {
    int found = -1;
    pthread_mutex_lock(&g_lock);
    for (unsigned i = 0; i < NBT_ACCESSORY_LINKS && found < 0; ++i) {
        if (g_links[i].link == link) found = static_cast<int>(i);
    }
    pthread_mutex_unlock(&g_lock);
    return found;
}

bool received(int, const uint8_t* data, size_t size, void* user) {
    const Managed* m = static_cast<const Managed*>(user);
    return m->cb(data, size, m->user);
}

} // namespace

#ifndef NBT_MANAGER_ONLY
bool UsbManaged::managed() {
    pthread_once(&g_once, setup);
    return g_managed;
}
#endif

bool UsbManaged::granted() {
    pthread_once(&g_once, setup);
    return g_accessory != NULL;
}

bool UsbManaged::start(UsbDirect*) {
    pthread_once(&g_once, setup);
    if (!g_accessory) {
#ifdef NBT_MANAGER_ONLY
        static bool said = false;
        managerOnlyOff(&said, "UsbManaged", "the capability accessory (NBT_ACCESSORY_FD): phones on USB");
#endif
        return false;
    }
    aoap::Identity id;
    aoap::fillIdentity(id, getenv("NBT_USB_MANUFACTURER"), getenv("NBT_USB_MODEL"));
    const app::Accessory::Identity identity = { id.manufacturer, id.model, id.description,
                                                id.version,      id.url,   id.serial };
    if (!g_accessory->hello(identity, kHelloMs)) {
        aoap::usbLog("[UsbManaged] NBT Manager did not take the identity: %s\n", strerror(errno));
        return false;
    }
    aoap::usbLog("[UsbManaged] phones are switched as '%s' / '%s' and read by NBT Manager%s\n", id.manufacturer,
                 id.model, g_accessory->driver_claimed() ? "" : " (it stops iDrive's accessory driver)");
    return true;
}

std::vector<std::string> UsbManaged::accessories() {
    std::vector<std::string> keys;
    app::Accessory::Device devices[8];
    const size_t n = g_accessory ? g_accessory->devices(devices, 8) : 0;
    for (size_t i = 0; i < n; ++i) keys.push_back(devices[i].key);   // the manager waits out iDrive's driver
    return keys;
}

UsbDirectLink* UsbManaged::open(UsbDirect* owner, const std::string& key) {
    const int number = g_accessory ? g_accessory->open(key.c_str(), kOpenMs) : -1;
    if (number < 0) {
        aoap::usbLog("[UsbManaged] %s: open failed: %s\n", key.c_str(), strerror(g_accessory ? errno : ENOTCONN));
        return NULL;
    }
    UsbDirectLink* link = new UsbDirectLink(owner, key, NULL);
    pthread_mutex_lock(&g_lock);
    g_links[number].link = link;
    g_links[number].cb = NULL;
    g_links[number].user = NULL;
    pthread_mutex_unlock(&g_lock);
    aoap::usbLog("[UsbManaged] %s: open as link %d\n", key.c_str(), number);
    return link;
}

bool UsbManaged::resetDevice(const std::string& key) {
    if (g_accessory && g_accessory->reset(key.c_str(), kResetMs)) {
        aoap::usbLog("[UsbManaged] %s: reset\n", key.c_str());
        return true;
    }
    aoap::usbLog("[UsbManaged] %s: reset failed: %s\n", key.c_str(), strerror(g_accessory ? errno : ENOTCONN));
    return false;
}

bool UsbManaged::takePresentAtStart(const std::string& key) {
    return g_accessory && g_accessory->take_present_at_start(key.c_str());
}

int UsbManaged::switchPhones(double min_age_s) {
    if (!g_accessory) return 0;
    const int n = g_accessory->switch_phones(static_cast<uint32_t>(min_age_s * 1000.0), kSwitchMs);
    const int error = n < 0 ? errno : 0;
    if (error && error != g_last_switch_error) aoap::usbLog("[UsbManaged] switch failed: %s\n", strerror(error));
    g_last_switch_error = error;
    if (n > 0) aoap::usbLog("[UsbManaged] %d phone(s) switched to accessory mode\n", n);
    return n < 0 ? 0 : n;
}

bool UsbManaged::driverClaimed() {
    return g_accessory && g_accessory->driver_claimed();
}

bool UsbManaged::startRx(UsbDirectLink* link, bool (*cb)(const uint8_t*, size_t, void*), void* user) {
    const int number = numberOf(link);
    if (number < 0 || !cb) return false;
    pthread_mutex_lock(&g_lock);
    g_links[number].cb = cb;
    g_links[number].user = user;
    pthread_mutex_unlock(&g_lock);
    return g_accessory->receive(number, &received, &g_links[number]);
}

bool UsbManaged::write(UsbDirectLink* link, const uint8_t* p, size_t n) {
    const int number = numberOf(link);
    return number >= 0 && g_accessory->write(number, p, n, -1);
}

void UsbManaged::abort(UsbDirectLink* link) {
    const int number = numberOf(link);
    if (number >= 0) g_accessory->abort(number);
}

const char* UsbManaged::why(UsbDirectLink* link) {
    const int number = numberOf(link);
    return number >= 0 ? g_accessory->why(number) : "not open";
}

void UsbManaged::close(UsbDirectLink* link) {
    const int number = numberOf(link);
    if (number >= 0) {
        g_accessory->close(number, kCloseMs);   // no callback after it
        pthread_mutex_lock(&g_lock);
        memset(&g_links[number], 0, sizeof(g_links[number]));
        pthread_mutex_unlock(&g_lock);
    }
    delete link;
}

} // namespace nbt

#endif // NBT_USB_MANAGED
