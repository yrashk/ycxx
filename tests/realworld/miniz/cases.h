// Each consumer uses the public zlib-compatible entry points and the header's
// own language linkage. Exchange one complete zlib stream per file.
#include <stdio.h>
#include <string.h>
#include <miniz.h>

#ifndef MINIZ_CASE_SUCCESS
#define MINIZ_CASE_SUCCESS 0
#endif

static unsigned char plain[196613];
static unsigned char decoded[sizeof plain + 1];
static unsigned char encoded[2 * sizeof plain];

// Known answers computed separately with Python zlib.crc32 and zlib.adler32.
static int prepare(const char *name, mz_ulong *size) {
    mz_ulong crc;
    mz_ulong adler;
    if (!strcmp(name, "empty")) {
        *size = 0;
        crc = 0;
        adler = 1;
    } else if (!strcmp(name, "short")) {
        *size = 9;
        memcpy(plain, "123456789", *size);
        crc = 0xcbf43926UL;
        adler = 0x091e01deUL;
    } else if (!strcmp(name, "repetitive")) {
        *size = 98304;
        for (mz_ulong i = 0; i < *size; ++i)
            plain[i] = "abc"[i % 3];
        crc = 0xeb7e667eUL;
        adler = 0x2540089eUL;
    } else if (!strcmp(name, "binary")) {
        // Incompressible bytes spanning several 65535-byte stored blocks.
        *size = sizeof plain;
        unsigned int x = 1;
        for (mz_ulong i = 0; i < *size; ++i) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            plain[i] = (unsigned char)x;
        }
        crc = 0x9eecda5dUL;
        adler = 0xd7f3125dUL;
    } else {
        return 2;
    }
    if (crc32(0, plain, *size) != crc)
        return 3;
    if (adler32(1, plain, *size) != adler)
        return 4;
    return 0;
}

static int verify(mz_ulong length, mz_ulong size) {
    mz_ulong consumed = length;
    mz_ulong written = sizeof decoded;
    if (uncompress2(decoded, &written, encoded, &consumed) != Z_OK)
        return 5;
    if (consumed != length || written != size || memcmp(decoded, plain, size))
        return 6;

    // Remove the last byte, then separately corrupt the Adler-32 trailer.
    written = sizeof decoded;
    int status = uncompress(decoded, &written, encoded, length - 1);
    if (status != Z_DATA_ERROR && status != Z_BUF_ERROR)
        return 7;
    written = sizeof decoded;
    encoded[length - 1] ^= 1;
    status = uncompress(decoded, &written, encoded, length);
    encoded[length - 1] ^= 1;
    if (status != Z_DATA_ERROR)
        return 8;
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 4)
        return 1;
    mz_ulong size;
    int result = prepare(argv[2], &size);
    if (result)
        return result;

    mz_ulong length;
    int producing = !strcmp(argv[1], "encode");
    if (producing) {
        mz_ulong bound = compressBound(size);
        length = bound;
        if (bound > sizeof encoded || compress(encoded, &length, plain, size) != Z_OK ||
            !length || length > bound)
            return 9;
        if (!strcmp(argv[2], "repetitive") && length >= size)
            return 10;
    } else if (!strcmp(argv[1], "decode")) {
        FILE *input = fopen(argv[3], "rb");
        if (!input)
            return 11;
        length = fread(encoded, 1, sizeof encoded, input);
        int complete = feof(input) && !ferror(input);
        if (fclose(input) || !complete || !length)
            return 12;
    } else {
        return 1;
    }

    result = verify(length, size);
    if (result)
        return result;
    if (producing) {
        FILE *output = fopen(argv[3], "wb");
        if (!output)
            return 13;
        size_t count = fwrite(encoded, 1, length, output);
        if (fclose(output) || count != length)
            return 14;
    }
    return MINIZ_CASE_SUCCESS;
}
