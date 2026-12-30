extern "C" {
#include "api.h"
}

static const char input[] = "argument";
static const char *outer;
static const char *inner;
static int current;
static int calls;
static bool failed;

template<unsigned long N>
static bool matches(const char *value, unsigned long size, const char (&expected)[N]) {
    if (!value || size != N) return false;
    for (unsigned long i = 0; i < N; ++i)
        if (value[i] != expected[i]) return false;
    return true;
}

extern "C" void report(int i, int kind, unsigned long size, const char *value) {
    if (i != current) failed = true;
    switch (++calls) {
    case 1:
        if (kind != 2 || !matches(value, size, "exercise") || (outer && value != outer))
            failed = true;
        outer = value;
        break;
    case 2:
        if (kind != 3 || !matches(value, size, "literal")) failed = true;
        break;
    case 3:
        if (kind != 4 || value != input) failed = true;
        break;
    case 4:
        if (!i || value == outer || (inner && value != inner)) failed = true;
        if (kind == 5) {
            if (!matches(value, size, "int verify(int)")) failed = true;
        } else if (kind != 1 || !matches(value, size, "verify")) {
            failed = true;
        }
        inner = value;
        break;
    default:
        failed = true;
    }
}

int main() {
    for (int n = -1; n <= 1; ++n) {
        current = n;
        calls = 0;
        if (exercise(n, input) != n || failed) return 1;
        if (calls != (n ? 4 : 3)) return 2;
    }
    return 0;
}
