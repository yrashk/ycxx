// WG14 N3096 6.7.6.3, 6.5.2.2. Handlers replace the next callback.
#include "config.h"

struct Meter;
typedef int (*Handler)(struct Meter *, int);
struct Meter {
    Handler step;
    int total;
    int runs;
};

static int active(struct Meter *m, int input);

static int idle(struct Meter *m, int input) {
    if (input != 1)
        return 0;
    ++m->runs;
    m->step = active;
    return 1;
}

static int active(struct Meter *m, int input) {
    if (input < 0)
        return 0;
    if (input == 0)
        m->step = idle;
    else
        m->total += input;
    return 1;
}

int main(void) {
    struct Meter meter = {idle, 0, 0};
    int stream[] = {0, 1, 5, -1, 2, 0, 0, 1, 4, 0};
    int accepted[] = {0, 1, 1, 0, 1, 1, 0, 1, 1, 1};
    for (int i = 0; i < 10; ++i)
        if (meter.step(&meter, stream[i]) != accepted[i])
            return 101;
    if (meter.step != idle || meter.total != 11 || meter.runs != 2)
        return 102;
    return BONUS;
}
