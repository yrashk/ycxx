extern "C" {
#include "api.h"
}

static int calls;
static Entry *saved;

static bool matches(Entry entry, int key, int count) {
    return entry.key == key && entry.count == count;
}

extern "C" int inspect(Entry *fixed, unsigned long fixed_bytes,
                       Entry *inferred, unsigned long inferred_bytes) {
    ++calls;
    if (fixed_bytes != 4 * sizeof(Entry) || inferred_bytes != 5 * sizeof(Entry))
        return 1;
    int value = calls == 1 ? -41 : 37;
    if (!matches(fixed[0], 0, 0) || !matches(fixed[1], value, 0) ||
        !matches(fixed[2], 13, 17) || !matches(fixed[3], 0, 0))
        return 2;
    if (!matches(inferred[0], 31, 0) || !matches(inferred[1], 0, 0) ||
        !matches(inferred[2], 0, 0) || !matches(inferred[3], 19, value))
        return 3;
    if (calls == 1)
        return matches(inferred[4], 23, 29) ? 0 : 4;
    if (calls == 2) {
        if (!matches(inferred[4], 23, 0))
            return 5;
        saved = inferred;
        inferred[4].count = 53;
    } else if (inferred != saved || !matches(inferred[4], 23, 53)) {
        return 6;
    }
    return 0;
}

int main() {
    if (automatic_rows(-41) || calls != 1)
        return 1;
    if (static_rows() || calls != 2)
        return 2;
    return static_rows() || calls != 3;
}
