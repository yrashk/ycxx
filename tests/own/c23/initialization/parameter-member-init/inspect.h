#include "api.h"

static int visits;

int inspect(const struct Frozen *r) {
    int prefixes[] = {43, -17, 31, -67, 0, -83};
    int suffixes[] = {0, -921, -59, 0, -921, 97};
    int i = visits++;
    if (i >= 6 || r->prefix != prefixes[i] || r->suffix != suffixes[i]) return 1;
    for (int j = 0; j < 3; ++j)
        if (r->values[j] != 0) return 2;
    return 0;
}
