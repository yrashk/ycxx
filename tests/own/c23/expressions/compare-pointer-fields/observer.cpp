extern "C" {
#include "api.h"
}

int main() {
    unsigned char data[5] = {};
    for (int i = 0; i <= 5; ++i) {
        for (int j = 0; j <= 5; ++j) {
            Range r{data + i, 29, data + j};
            if (before(&r) != (i < j)) return 1;
            if (after(&r) != (i > j)) return 2;
            if (at_most(&r) != (i <= j)) return 3;
            if (at_least(&r) != (i >= j)) return 4;
            if (r.cursor != data + i || r.end != data + j || r.guard != 29) return 5;
            if (span(&r) != j - i) return 6;
            if (has_room(&r) != (i < j)) return 7;
        }
    }
    return 0;
}
