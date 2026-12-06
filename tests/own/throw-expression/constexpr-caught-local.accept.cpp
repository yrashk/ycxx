// [expr.const.core] The exception object is destroyed within the constant evaluation.
// XFAIL: clang Clang 23 rejects an evaluated throw during constant evaluation.
constexpr int caught(int value) {
    try {
        if (value == 0)
            return 7;
        throw value;
    } catch (int payload) {
        return payload + 1;
    }
}

static_assert(caught(0) == 7);
static_assert(caught(41) == 42);
