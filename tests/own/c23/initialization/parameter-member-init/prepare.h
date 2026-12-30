#include "api.h"

int omitted(int x) {
    struct Frozen r = {x};
    return inspect(&r);
}

int spelled(int x) {
    struct Frozen r = {x, {}, -921};
    return inspect(&r);
}

int reversed(int x, int y) {
    struct Frozen r = {y, {}, x};
    x = 0;
    y = 0;
    return inspect(&r);
}

int difference(int x, int y) {
    struct Pair pair = {x, y};
    return pair.first - pair.second;
}
