extern "C" {
#include "api.h"
}

static int calls;

static bool matches(const Frame &f, int lead, int left, int right, int tail) {
    return f.lead == lead && f.pair.left == left && f.pair.right == right && f.tail == tail;
}

extern "C" int check_local(Frame *p) {
    ++calls;
    return !matches(*p, 3, -5, 7, 11);
}

extern "C" int check_rows(Frame *rows, unsigned long bytes) {
    ++calls;
    if (bytes != 3 * sizeof(Frame))
        return 1;
    if (!matches(rows[0], 13, 17, -79, 19) || !matches(rows[1], 23, 29, 31, 37))
        return 2;
    return !matches(rows[2], 41, 43, 0, 0);
}

extern "C" int check_literals(Frame *a, Frame *b) {
    ++calls;
    if (a == b || !matches(*a, 47, 53, -83, 61))
        return 1;
    a->pair.left = 89;
    return !matches(*b, 67, 71, 0, 73);
}

int main() {
    if (local_frame(-5) || calls != 1)
        return 1;
    if (frame_array(-79) || calls != 2)
        return 2;
    return frame_literals(-83) || calls != 3;
}
