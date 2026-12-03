// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 NBTFoundry. A file of NBTFoundry's fork, not of NBT-AAD: seam S14.
//
// NBT_SDK_TLS: AACryptor on the NBT App SDK's TLS client (nbt::app::TlsClient, mbedTLS in libnbt-tls) instead of
// the head unit's OpenSSL. Same contract as aa_cryptor.cpp's (aa_cryptor.hpp): TLS 1.2 client, the head unit
// certificate aa_cryptor.cpp holds (aaHeadUnitCertPem/KeyPem, its hook), the phone's not checked; the records the
// session carries in its own frames go through memory.
#ifdef NBT_SDK_TLS

#include "aa_cryptor.hpp"

#include <stdio.h>
#include <string.h>

namespace nbt {

const char* aaHeadUnitCertPem();
const char* aaHeadUnitKeyPem();

AACryptor::AACryptor() : started_(false), is_handshake_complete_(false) { last_error_[0] = 0; }

AACryptor::~AACryptor() { cleanup(); }

bool AACryptor::init() {
    cleanup();
    if (!tls_.start(aaHeadUnitCertPem(), aaHeadUnitKeyPem())) {
        printf("[AACryptor] TLS could not start: %s\n", tls_.error());
        snprintf(last_error_, sizeof(last_error_), "start: %s", tls_.error());
        return false;
    }
    started_ = true;
    printf("[AACryptor] TLS 1.2 client from the NBT App SDK, head unit certificate loaded\n");
    return true;
}

void AACryptor::cleanup() {
    tls_.stop();
    started_ = false;
    is_handshake_complete_ = false;
}

bool AACryptor::readPendingBio(std::vector<uint8_t>& out_data) {
    out_data.clear();
    const size_t n = tls_.pending();
    if (n) {
        out_data.resize(n);
        out_data.resize(tls_.take(&out_data[0], n));
    }
    return !out_data.empty();
}

bool AACryptor::startHandshake(std::vector<uint8_t>& out_handshake_bytes) {
    if (!started_) return false;
    readPendingBio(out_handshake_bytes);   // the ClientHello start() made
    printf("[AACryptor] TLS ClientHello with the head unit certificate (%u bytes)\n",
           static_cast<unsigned>(out_handshake_bytes.size()));
    return !out_handshake_bytes.empty();
}

bool AACryptor::processHandshakeData(const uint8_t* in_data, size_t in_len, std::vector<uint8_t>& out_handshake_bytes) {
    if (!started_ || in_len == 0) return false;
    if (!tls_.feed(in_data, in_len)) {
        snprintf(last_error_, sizeof(last_error_), "handshake: %s", tls_.error());
        printf("[AACryptor] TLS handshake failed: %s\n", tls_.error());
    }
    readPendingBio(out_handshake_bytes);
    if (!is_handshake_complete_ && tls_.connected()) {
        is_handshake_complete_ = true;
        printf("[AACryptor] >>> TLS HANDSHAKE FINISHED! Secure tunnel active. Cipher: %s\n", tls_.cipher());
    }
    return true;
}

bool AACryptor::encrypt(const uint8_t* plain_data, size_t plain_len, std::vector<uint8_t>& out_encrypted) {
    if (!started_ || !is_handshake_complete_) return false;
    if (!tls_.write(plain_data, plain_len)) {
        snprintf(last_error_, sizeof(last_error_), "write: %s", tls_.error());
        out_encrypted.clear();
        return false;
    }
    return readPendingBio(out_encrypted);
}

bool AACryptor::decrypt(const uint8_t* encrypted_data, size_t encrypted_len, std::vector<uint8_t>& out_decrypted) {
    out_decrypted.clear();
    if (!started_ || !is_handshake_complete_ || encrypted_len == 0) return false;
    const bool ok = tls_.feed(encrypted_data, encrypted_len);
    const size_t n = tls_.readable();
    if (n) {
        out_decrypted.resize(n);
        out_decrypted.resize(tls_.read(&out_decrypted[0], n));
    }
    if (out_decrypted.empty()) {
        if (ok)
            snprintf(last_error_, sizeof(last_error_), "no whole record yet (%u bytes in)", (unsigned)encrypted_len);
        else
            snprintf(last_error_, sizeof(last_error_), "read: %s", tls_.error());
    }
    return !out_decrypted.empty();
}

size_t AACryptor::pendingOut() const { return tls_.pending(); }

} // namespace nbt

#endif // NBT_SDK_TLS
