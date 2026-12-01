// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S1.
#ifndef NBT_PATHS_MANAGED_HPP
#define NBT_PATHS_MANAGED_HPP

// A third install over the hand and package ones (nbt_paths.hpp): an app manager (NBT Manager) starts nbt-aad itself
// and gives it NBT_DATA_DIR, a folder of its own. That folder is then the app, data and conf dir: nothing under
// /opt/aa, /var/opt/aa or the package's folders is read or written, so files left by an earlier install change
// nothing. It comes from the environment, so every program the daemon starts agrees without being told; the iDrive
// app never has it. nbt_paths.hpp asks managed() first in each of its folder functions.
// Host-tested in nf-android-auto (tests/managed_paths_test.cpp).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

namespace nbt {

// Pure: whether an NBT_DATA_DIR value can be the managed install's folder. Absolute, without "." or ".." components or
// a trailing '/', and short enough for a FilePath with a name of up to 63 characters.
inline bool managedDirValid(const char* dir) {
    if (!dir || dir[0] != '/' || strlen(dir) > 95 || dir[strlen(dir) - 1] == '/') return false;
    for (const char* p = dir; *p; ++p) {
        if (p[0] != '/') continue;
        if (p[1] == '/') return false;
        if (p[1] == '.' && (p[2] == '/' || p[2] == 0)) return false;
        if (p[1] == '.' && p[2] == '.' && (p[3] == '/' || p[3] == 0)) return false;
    }
    return true;
}

// The managed install's folder (NBT_DATA_DIR, an existing directory), or NULL. Looked at once per program; host tests
// forget it to look again.
struct ManagedDirCache { int state; char dir[96]; };   // state -1 not looked yet, 0 none, 1 dir
inline ManagedDirCache& managedDirCache() {
    static ManagedDirCache c = { -1, { 0 } };
    return c;
}
inline void forgetManagedDir() { managedDirCache().state = -1; }
inline const char* managedDir() {
    ManagedDirCache& c = managedDirCache();
    if (c.state < 0) {
        const char* e = getenv("NBT_DATA_DIR");
        struct stat st;
        c.state = managedDirValid(e) && stat(e, &st) == 0 && S_ISDIR(st.st_mode) ? 1 : 0;
        if (c.state) snprintf(c.dir, sizeof(c.dir), "%s", e);
    }
    return c.state == 1 ? c.dir : NULL;
}
inline bool managed() { return managedDir() != NULL; }

// <managed dir>/<name>, in a static buffer for the program's life (the daemon's path stands in spawn argvs).
inline const char* managedPath(const char* name) {
    static char s_path[112];
    snprintf(s_path, sizeof(s_path), "%s/%s", managedDir(), name);
    return s_path;
}

} // namespace nbt

#endif
