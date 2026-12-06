// [expr.const.core], [except.handle] The matching handler runs in the caller.
// XFAIL: clang Clang 23 rejects an evaluated throw during constant evaluation.
constexpr void raise(int value) {
    if (value != 0)
        throw value;
}

constexpr int read(int value) {
    int result = 17;
    try {
        raise(value);
    } catch (int payload) {
        result = payload;
    }
    return result;
}

static_assert(read(0) == 17);
static_assert(read(39) == 39);
