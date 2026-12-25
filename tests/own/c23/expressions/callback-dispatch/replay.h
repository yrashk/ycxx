#include "meter.h"

int replay(void) {
    struct Meter meter = {17, add, 10};
    int stream[] = {3, 7, -2, 1};
    int expected[] = {13, 6, 4, 3};
    for (int i = 0; i < 4; ++i) {
        if (meter.step(&meter, stream[i]) != expected[i]) return 1;
        if (meter.total != expected[i]) return 2;
    }
    if (meter.step != add || meter.guard != 17) return 3;
    return 0;
}

int forward(struct Meter *p) {
    struct Meter local = {17, add, 10};
    return local.step(p, 1);
}
