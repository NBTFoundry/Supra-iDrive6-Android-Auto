// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S23 (audio_route_sdk.hpp).
#include "audio/audio_route_sdk.hpp"

#include "nbt/app/audio_route.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {
namespace audiosdk {

bool configure(std::string& path, std::string& suffix) {
    if (!suffix.empty()) {
        printf("[AudioRoute] NBT_AUDIOCONN_SUFFIX ignored: the SDK runs audioconn without a shell\n");
        suffix.clear();
    }
    char found[128];
    path.clear();
    if (!nbt::app::AudioRoute::find_binary(found, sizeof(found))) {
        printf("[AudioRoute] audioconn not found; automatic routing disabled.\n");
        return false;
    }
    path = found;
    printf("[AudioRoute] using %s (through the SDK)\n", found);
    return true;
}

bool parse(const std::string& command, std::string& path, char& op, unsigned* args, int& count) {
    static const char kTail[] = " 2>&1";
    const size_t tail = sizeof(kTail) - 1;
    count = 0;
    if (command.size() <= tail || command.compare(command.size() - tail, tail, kTail) != 0) return false;
    const std::string body = command.substr(0, command.size() - tail);
    const size_t flag = body.find(" -");
    if (flag == std::string::npos || flag == 0 || flag + 2 >= body.size()) return false;
    path = body.substr(0, flag);
    op = body[flag + 2];
    size_t at = flag + 3;
    while (at < body.size()) {
        if (count == 2 || body.compare(at, 3, " 0x") != 0) return false;
        char* end = NULL;
        const unsigned long v = strtoul(body.c_str() + at + 3, &end, 16);
        if (end == body.c_str() + at + 3 || v > 0xffffffffUL) return false;
        args[count++] = static_cast<unsigned>(v);
        at = static_cast<size_t>(end - body.c_str());
    }
    return true;
}

int run(const std::string& command, int maxLines) {
    std::string path;
    char op = 0;
    unsigned args[2] = {0, 0};
    int count = 0;
    if (!parse(command, path, op, args, count)) {
        printf("[AudioRoute] not run: unexpected command\n");
        return -1;
    }
    uint32_t values[2] = {args[0], args[1]};
    char out[4096];
    const int status = nbt::app::AudioRoute::run(path.c_str(), op, values, count, out, sizeof(out));
    int lines = 0;
    for (char* line = out; *line && lines < maxLines;) {
        char* next = strchr(line, '\n');
        if (next) *next = '\0';
        size_t n = strlen(line);
        while (n > 0 && line[n - 1] == '\r') line[--n] = '\0';
        if (n > 0) {
            printf("[AudioRoute]   | %s\n", line);
            ++lines;
        }
        if (!next) break;
        line = next + 1;
    }
    return status;
}

}  // namespace audiosdk
}  // namespace nbt
