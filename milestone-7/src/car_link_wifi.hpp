// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S18 (car_link_managed.hpp).
//
// What alt_wifi.hpp's interface helpers need of seam S18, apart so that alt_wifi.hpp does not include the rest.
#ifndef NBT_CAR_LINK_WIFI_HPP
#define NBT_CAR_LINK_WIFI_HPP
#ifdef NBT_CAR_LINK_MANAGED

#include <string>

namespace nbt {
namespace carlink {

#ifdef NBT_MANAGER_ONLY
inline bool wifiManaged() { return true; }
#else
bool wifiManaged();   // NBT_WIFI_FD given
#endif
// The address of uap0 (the CarPlay hotspot) or wfd0 (Wi-Fi Direct) as the manager reads it; false when it has none,
// for another interface, or without the channel.
bool interfaceIpv4(const char* ifname, std::string& ip);
// The same, with what was asked in `why` for the status line.
bool interfaceHasAddress(const char* ifname, std::string* why);

}  // namespace carlink
}  // namespace nbt

// NBT-AAD's own passphrase on the car's Wi-Fi Direct group (wfd_own.hpp) is never set through the manager.
#define NBT_WFD_OWN_ALLOWED (!nbt::carlink::wifiManaged())

#else

#define NBT_WFD_OWN_ALLOWED true

#endif  // NBT_CAR_LINK_MANAGED
#endif  // NBT_CAR_LINK_WIFI_HPP
