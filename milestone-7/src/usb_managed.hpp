// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S16.
//
// NBT_USB_MANAGED: given NBT_ACCESSORY_FD (NBT Manager's capability `accessory`, bridge 1.19), UsbDirect and its
// links go through NBT Manager (the NBT App SDK's nbt::app::Accessory) instead of libusbdi: the manager switches the
// phones with the daemon's identity, keeps iDrive's accessory driver away and carries each accessory's bulk pair.
// No /dev/android* or /dev/oap* node is used then. Without NBT_ACCESSORY_FD, UsbDirect as before. Same contract as
// usb_direct.hpp; the receive callback runs on the SDK's thread.
#ifndef NBT_USB_MANAGED_HPP
#define NBT_USB_MANAGED_HPP
#ifdef NBT_USB_MANAGED

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace nbt {

namespace aoap {
struct Identity;
}
class UsbDirect;
class UsbDirectLink;

struct UsbManaged {
    // Whether NBT_ACCESSORY_FD was given (the first call sets the channel up, once per process). Always with
    // NBT_MANAGER_ONLY (nbt_manager_only.hpp): then a missing channel leaves phones on USB off.
#ifdef NBT_MANAGER_ONLY
    static bool managed() { return true; }
#else
    static bool managed();
#endif

    static bool granted();                 // whether the manager gave the channel (phones on USB usable)
    static bool start(UsbDirect* owner);   // a session with the daemon's identity
    static std::vector<std::string> accessories();
    static UsbDirectLink* open(UsbDirect* owner, const std::string& key);
    static bool resetDevice(const std::string& key);
    static bool takePresentAtStart(const std::string& key);
    static int switchPhones(double min_age_s);
    static bool driverClaimed();

    static bool startRx(UsbDirectLink* link, bool (*cb)(const uint8_t* data, size_t n, void* user), void* user);
    static bool write(UsbDirectLink* link, const uint8_t* p, size_t n);
    static void abort(UsbDirectLink* link);
    static const char* why(UsbDirectLink* link);
    static void close(UsbDirectLink* link);   // deletes it
};

} // namespace nbt

// One line at the top of a UsbDirect or UsbDirectLink method: the managed path when NBT_ACCESSORY_FD was given.
#define NBT_USB_MANAGED_HOOK(call) \
    do { \
        if (UsbManaged::managed()) return call; \
    } while (0)

// Whether a link holds io-usb objects of its own (false for a managed one).
#define NBT_USB_DIRECT_OBJECTS (!UsbManaged::managed())

#else
#define NBT_USB_MANAGED_HOOK(call) \
    do { \
    } while (0)
#define NBT_USB_DIRECT_OBJECTS true
#endif // NBT_USB_MANAGED
#endif
