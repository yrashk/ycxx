#include "api.h"

int receive(Entry *source, Entry value) {
    if (source == &value) return 1;
    source->time = 99;
    if (value.time != 17 || value.delta != -5) return 2;
    value.delta = 33;
    return source->delta != -5;
}

int combine(int a, int b, int c, int d, int e, int f, int g, struct Packet p, int tail) {
    if (a != 1 || b != 2 || c != 3 || d != 4 || e != 5 || f != 6 || g != 7) return 5;
    if (p.a != 7 || p.b != -11 || p.c != 13 || p.d != -17) return 6;
    return tail != 8;
}
