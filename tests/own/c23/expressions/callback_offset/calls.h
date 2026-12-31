#include "api.h"

int invoke(Visit cb, unsigned char *buffer, unsigned long n, void *ctx) {
    return cb(buffer + n, (int)n, ctx);
}

int indirect(Visit cb, unsigned char *buffer, unsigned long n, void *ctx) {
    return (*cb)(buffer + n, (int)n, ctx);
}
