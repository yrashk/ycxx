extern "C" {
#include "api.h"
}

int main() {
    Interval a = interval(17);
    Report first = report();
    Interval b = interval(-7);
    if (a.start != -11 || a.end != 17 || b.start != -11 || b.end != -7)
        return 1;
    for (int i = 0; i < 5; ++i) {
        if (first.slots[i] != 0)
            return 2;
        first.slots[i] = 31 + i;
    }
    Report second = report();
    for (int i = 0; i < 5; ++i) {
        if (second.slots[i] != 0 || first.slots[i] != 31 + i)
            return 3;
    }
    return 0;
}
