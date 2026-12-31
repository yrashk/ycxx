extern "C" {
#include "api.h"
}

static int calls;
static Span *saved;

static bool matches(const Span &row, int low, int high, int step) {
    return row.low == low && row.high == high && row.step == step;
}

extern "C" int observe(Span *rows, unsigned long bytes) {
    ++calls;
    if (bytes != 4 * sizeof(Span))
        return 1;
    if (calls == 1) {
        if (!matches(rows[0], 11, -23, 17) || !matches(rows[1], 0, 0, 19))
            return 2;
        if (!matches(rows[2], 0, 29, 31) || !matches(rows[3], 37, 0, 0))
            return 3;
        return 0;
    }
    if (!matches(rows[0], 41, 43, 53) || !matches(rows[1], 71, 0, 0))
        return 4;
    if (!matches(rows[2], 0, 0, 73) || !matches(rows[3], 79, 83, calls == 2 ? 0 : 89))
        return 5;
    if (calls == 2) {
        saved = rows;
        rows[3].step = 89;
    } else if (rows != saved) {
        return 6;
    }
    return 0;
}

int main() {
    if (automatic_rows(-23) || calls != 1)
        return 1;
    if (static_rows() || calls != 2)
        return 2;
    return static_rows() || calls != 3;
}
