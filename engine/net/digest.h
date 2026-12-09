#pragma once

#include "base/types.h"

#include <stddef.h>

// Fingerprints of bytes, from the TLS library that is here for https anyway.
namespace nx
{
    // 16 bytes.
    void md5(const void* data, size_t size, u8* out);
    // 20 bytes.
    void sha1(const void* data, size_t size, u8* out);
    // 32 bytes.
    void sha256(const void* data, size_t size, u8* out);

    // Reads exactly expected bytes plus an EOF check, using bounded scratch.
    // The reader returns false on I/O failure, true with count=0 at EOF.
    // On failure, out is cleared. No whole-file allocation is required.
    using DigestReader = bool (*)(void* user,void* buffer,size_t capacity,size_t& count);
    bool sha256Stream(DigestReader reader,void* user,u64 expected,u8* out);
}
