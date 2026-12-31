extern "C" {
#include "api.h"
}

static Gauge first{11, 17, 23};
static Gauge second{29, 31, 37};
static int calls;
static int last;

extern "C" Gauge *select_gauge(int key) {
    ++calls;
    last = key;
    if (key == 1) return &first;
    if (key == 2) return &second;
    return nullptr;
}

int main() {
    write_reading(&first, -41);
    if (first.reading != -41 || calls != 0) return 1;
    if (prepare(2) != &second || last != 2 || calls != 1) return 2;
    if (first.reading != -41 || second.reading != 0) return 3;
    if (prepare(0) != nullptr || last != 0 || calls != 2) return 4;
    if (first.reading != -41 || second.reading != 0) return 5;
    if (prepare(1) != &first || last != 1 || calls != 3 || first.reading != 0) return 6;
    return first.label != 11 || first.guard != 23 || second.label != 29 || second.guard != 37;
}
