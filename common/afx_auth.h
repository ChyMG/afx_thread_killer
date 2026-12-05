#pragma once

#include "afx_sha256.h"

static const uint8_t afx_auth_key[32] = {
    0x41, 0x46, 0x58, 0x2f, 0x54, 0x68, 0x72, 0x65,
    0x61, 0x64, 0x2d, 0x4b, 0x69, 0x6c, 0x6c, 0x65,
    0x72, 0x2d, 0x32, 0x2e, 0x30, 0x2d, 0x41, 0x75,
    0x74, 0x68, 0x2d, 0x4b, 0x65, 0x79, 0x2d, 0x31
};

static inline size_t afx_auth_u32_to_dec(uint32_t value, char *out)
{
    char temp[16];
    size_t length = 0;
    size_t i;
    if (value == 0) {
        out[0] = '0';
        return 1;
    }
    while (value > 0) {
        temp[length++] = (char)('0' + (value % 10));
        value /= 10;
    }
    for (i = 0; i < length; ++i) {
        out[i] = temp[length - i - 1];
    }
    return length;
}

static inline void afx_auth_response(const uint8_t nonce[32], uint32_t pid, char output[65])
{
    static const char hex[] = "0123456789abcdef";
    struct afx_sha256_ctx ctx;
    uint8_t digest[32];
    char pid_text[16];
    const size_t pid_length = afx_auth_u32_to_dec(pid, pid_text);
    size_t i;

    afx_sha256_init(&ctx);
    afx_sha256_update(&ctx, afx_auth_key, sizeof(afx_auth_key));
    afx_sha256_update(&ctx, nonce, 32);
    afx_sha256_update(&ctx, (const uint8_t *)pid_text, pid_length);
    afx_sha256_final(&ctx, digest);

    for (i = 0; i < 32; ++i) {
        output[i * 2] = hex[digest[i] >> 4];
        output[i * 2 + 1] = hex[digest[i] & 0x0f];
    }
    output[64] = '\0';
}

static inline int afx_auth_hex_value(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

static inline int afx_auth_hex_to_bytes(const char *hex, uint8_t *output, size_t output_size)
{
    size_t i;
    for (i = 0; i < output_size; ++i) {
        const int high = afx_auth_hex_value(hex[i * 2]);
        const int low = afx_auth_hex_value(hex[i * 2 + 1]);
        if (high < 0 || low < 0) {
            return -1;
        }
        output[i] = (uint8_t)((high << 4) | low);
    }
    return 0;
}
