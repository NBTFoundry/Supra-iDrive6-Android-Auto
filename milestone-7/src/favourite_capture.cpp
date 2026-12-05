// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S24 (favourite_capture.hpp).
#include "favourite_capture.hpp"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "car_profile_sdk.hpp"
#include "nbt/app/capture.hpp"
#include "nbt_manager_only.hpp"

namespace nbt {
namespace favcap {
namespace {

const int kCopyMs = 3000;   // LayerManager writes the whole panel
const int kBarMs = 1000;

app::Capture* g_capture = NULL;

// Says the first few failures of each kind.
bool told(int* count) { return (*count)++ < 3; }

bool is(const char* a, const char* b) { return a && !strcmp(a, b); }

// The copy's bytes into `path`, as LayerManagerControl's dump would leave them.
bool copyTo(const char* path) {
    static int failed = 0;
    const int in = g_capture ? g_capture->copy(kCopyMs) : -1;
    if (in < 0) {
        if (told(&failed)) printf("[Favourites] no copy of iDrive's favourites bar from NBT Manager (%s)\n", strerror(errno));
        return false;
    }
    const int out = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    bool ok = out >= 0;
    char block[16384];
    while (ok) {
        const ssize_t n = read(in, block, sizeof(block));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            ok = n == 0;
            break;
        }
        for (ssize_t put = 0; ok && put < n;) {
            const ssize_t w = write(out, block + put, (size_t)(n - put));
            if (w < 0 && errno == EINTR) continue;
            ok = w > 0;
            if (ok) put += w;
        }
    }
    if (out >= 0 && close(out) != 0) ok = false;
    close(in);
    if (!ok && told(&failed)) printf("[Favourites] the copy could not be written to %s (%s)\n", path, strerror(errno));
    return ok;
}

}  // namespace

#ifndef NBT_MANAGER_ONLY
bool managed() {
    const char* fd = getenv("NBT_CAPTURE_FD");
    return fd && *fd;
}
#endif

bool start(int* w, int* h) {
    static bool said = false;
    if (!g_capture) {
        app::Capture* c = new app::Capture();
        if (!c->init()) {
            delete c;
            managerOnlyOff(&said, "Favourites", "copies of iDrive's favourites bar (capture)");
            return false;
        }
        g_capture = c;
    }
    carProfileDisplaySize(*w, *h);
    if (*w <= 0 || *h <= 0) {
        printf("[Favourites] no panel size from Screen: no strip\n");
        return false;
    }
    printf("[Favourites] iDrive's favourites bar through NBT Manager (capture), panel %dx%d\n", *w, *h);
    return true;
}

bool bar(bool visible) {
    static int failed = 0;
    if (g_capture && g_capture->bar(visible, kBarMs)) return true;
    if (told(&failed))
        printf("[Favourites] NBT Manager did not %s the strip (%s)\n", visible ? "show" : "hide",
               g_capture ? strerror(errno) : "no channel");
    return false;
}

int command(const char* const* input) {
    int n = 0;
    while (input[n]) ++n;
    if (n == 6 && is(input[1], "set") && is(input[2], "surface") && is(input[3], "1283") && is(input[4], "visibility"))
        return bar(is(input[5], "1")) ? 0 : 1;
    if (n == 6 && is(input[1], "dump") && is(input[2], "surface") && is(input[3], "256") && is(input[4], "to"))
        return copyTo(input[5]) ? 0 : 1;
    static int other = 0;
    if (told(&other)) printf("[Favourites] not through NBT Manager: %s %s ...\n", n > 1 ? input[1] : "", n > 2 ? input[2] : "");
    return -1;
}

}  // namespace favcap
}  // namespace nbt
