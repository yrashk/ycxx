#include "api.h"

int both(int seed, int x) {
    int ok = seed;
    ok = ok && (run(x) == Good);
    return ok;
}

int either(int seed, int x) {
    int ok = seed;
    ok = ok || (run(x) == Good);
    return ok;
}

int mixed(int seed, int x) {
    int ok = seed;
    ok = ok && (choose(x, Fast) != Bad);
    return ok;
}
