// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seams S18, S19 and S20.
//
// NBT_CAR_LINK_MANAGED: given the channels of NBT Manager's bridge 1.21 capabilities, the wireless start and the
// packet captures go through the manager (the NBT App SDK's nbt::app::Wifi, Spp and Tap):
//   S18 wifi  the network a phone is told (SSID, passphrases, BSSID, the head unit's address) and whether an interface
//             has an address come from NBT_WIFI_FD: no car files, no ifconfig or arp, no passphrase of the daemon's
//             own on the Wi-Fi Direct group
//   S19 spp   the Bluetooth serial links are listed and opened by the manager (NBT_SPP_FD), which hands the open link
//             over; the daemon's choice of link (direction, holds, foreign links) is unchanged
//   S20 tap   the gesture camera's datagrams (UDP 30567) and iDrive's requests to the KOMBI (TCP 30502) are copies
//             from NBT_TAP_FD (policy udp:30567@vlan73,tcp:30502@vlan73): no /dev/bpf
// Without a variable (an older manager, or no grant), that part as before. With NBT_MANAGER_ONLY always managed: a
// channel the manager did not grant leaves that part off.
//
// Included whatever the build: the NBT_SPP_* macros are the direct calls without NBT_CAR_LINK_MANAGED.
#ifndef NBT_CAR_LINK_MANAGED_HPP
#define NBT_CAR_LINK_MANAGED_HPP

#include <fcntl.h>
#include <unistd.h>

#ifdef NBT_CAR_LINK_MANAGED

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "wireless_setup.hpp"   // nbt::ApInfo
#include "car_link_wifi.hpp"     // wifiManaged(), interfaceIpv4()

namespace nbt {
namespace riclist {
class FrameSource;
}
namespace carlink {

#ifdef NBT_MANAGER_ONLY
inline bool sppManaged() { return true; }
inline bool tapManaged() { return true; }
#else
bool sppManaged();   // NBT_SPP_FD given
bool tapManaged();   // NBT_TAP_FD given
#endif

// S18. The networks the manager can tell a phone: Wi-Fi Direct (`direct`), the CarPlay hotspot (`hotspot`).
bool wifiKnown(bool direct, bool hotspot);
// One entry per passphrase the manager knows for that network, the current one first (none: unknown or no channel).
void wifiAps(bool direct, std::vector<ApInfo>* out);
// The wireless thread's choices (main.cpp's ApChoice: ap, path, ifn, direct) for that network.
template <class Choice>
inline void wifiChoices(bool direct, const char* ifn, std::vector<Choice>& out) {
    std::vector<ApInfo> aps;
    wifiAps(direct, &aps);
    for (size_t i = 0; i < aps.size(); ++i) {
        Choice c;
        c.ap = aps[i];
        c.path = direct ? "NBT Manager (Wi-Fi Direct)" : "NBT Manager (CarPlay hotspot)";
        c.ifn = ifn;
        c.direct = direct;
        out.push_back(c);
    }
}
// The wireless thread's line when the manager knows no network of that kind.
void logNoNetwork(bool direct, int recheckSec);
// S19. Asks for the links there now; sppPresent() answers from that until the next scan.
void sppScan();
bool sppPresent(int node);
// The open link, the caller's; -1 with errno (ENOENT: no such link now).
int sppOpen(int node);
int sppOpenPath(const char* path);   // "/dev/btspp<n>"

// S20. Each gesture's id to `fn`, from the tap's thread, until gestureStop(). False without the channel.
bool gestureStart(void (*fn)(int id, void* user), void* user);
void gestureStop();
// iDrive's frames to the KOMBI for KombiMedia (cluster/ric_media.hpp); NULL without the channel.
riclist::FrameSource* kombiSource();

}  // namespace carlink
}  // namespace nbt

#define NBT_SPP_SCAN() \
    do { \
        if (nbt::carlink::sppManaged()) nbt::carlink::sppScan(); \
    } while (0)
#define NBT_SPP_GONE(i, path) \
    (nbt::carlink::sppManaged() ? !nbt::carlink::sppPresent(i) : access(path, F_OK) != 0)
#define NBT_SPP_OPEN(i, path) (nbt::carlink::sppManaged() ? nbt::carlink::sppOpen(i) : open(path, O_RDWR))
#define NBT_SPP_OPEN_PATH(path) \
    (nbt::carlink::sppManaged() ? nbt::carlink::sppOpenPath(path) : open(path, O_RDWR))

#else

#define NBT_SPP_SCAN() \
    do { \
    } while (0)
#define NBT_SPP_GONE(i, path) (access(path, F_OK) != 0)
#define NBT_SPP_OPEN(i, path) open(path, O_RDWR)
#define NBT_SPP_OPEN_PATH(path) open(path, O_RDWR)

#endif  // NBT_CAR_LINK_MANAGED
#endif  // NBT_CAR_LINK_MANAGED_HPP
