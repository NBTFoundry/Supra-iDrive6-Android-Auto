// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry
// NBTFoundry: the seams' headers, included before every NBT-AAD source by NBTFoundry's build
// (-include, nf-android-auto's Makefile), so that NBT-AAD's own files carry no include lines of ours
// and a move to its next release does not conflict on them. Generated from the hooks; one line each.
#ifndef NBTFOUNDRY_SEAMS_HPP
#define NBTFOUNDRY_SEAMS_HPP
#ifdef __cplusplus
#ifdef NBT_MIC_FEED
#include "audio/mic_feed.hpp"
#endif
#include "panel_managed.hpp"
#include "car_link_wifi.hpp"
#ifdef NBT_CAR_PROFILE_SDK
#include "car_profile_sdk.hpp"
#endif
#include "nbt_paths_managed.hpp"
#ifdef NBT_CLUSTER_AUTO
#include "cluster/cluster_auto.hpp"
#endif
#ifdef NBT_SPEECH_MIX
#include "audio/speech_mix.hpp"
#endif
#ifdef NBT_DSI_BRIDGE
#include "dsi_bridge.hpp"
#endif
#include "usb_managed.hpp"
#include "nbt_manager_only.hpp"
#include "route_managed.hpp"
#ifdef NBT_AUDIO_ROUTE_SDK
#include "audio/audio_route_sdk.hpp"
#endif
#ifdef NBT_FAVOURITE_CAPTURE
#include "favourite_capture.hpp"
#endif
#ifdef NBT_SDK_VIDEO
#include "video_sdk.hpp"
#endif
#ifdef NBT_CONTROLLER_FEED
#include "car/controller_feed.hpp"
#endif
#ifdef NBT_SOMEIP_LINK
#include "cluster/someip_link.hpp"
#endif
#include "car_link_managed.hpp"
#ifdef NBT_MOST_BRIDGE
#include "most/bridge.hpp"
#endif
#include "wifi_retry.hpp"
#ifdef NBT_CLUSTER_PROBE
#include "cluster/cluster_probe.hpp"
#endif
#endif
#endif
