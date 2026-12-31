// N3096 6.2.4, 6.5.2.5 and 6.7.10. Each visit initializes all three members.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int compare(int n) {
    return compare_points(&(struct Point){-19, n, 37,}, &(struct Point){n,});
}

int repeat(int n) {
again:
    inspect_point(&(struct Point){n, {}, -7});
    n = n - 1;
    if (n > 0) goto again;
    return n;
}

int convert(unsigned char byte) {
    return (struct Point){11, byte}.y;
}
