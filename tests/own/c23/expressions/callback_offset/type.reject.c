// N3096 6.5.2.2p2 and 6.5.16.1. A displaced byte pointer cannot supply an int pointer.
typedef int (*Edit)(int *, int, void *);
int bad(Edit cb, unsigned char *buffer, unsigned long n, void *ctx) {
    return (*cb)(buffer + n, (int)n, ctx);
}
//! error[ycxx]@4:18
//! error[gcc]@4:25
//! error[clang]@4:18
