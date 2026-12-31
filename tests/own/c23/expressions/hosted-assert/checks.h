#undef NDEBUG
#include <assert.h>
enum { CheckBound = 3 };
static void verify(int i) {
    assert(!i);
    assert(i < CheckBound);
}

static int enabled(void) {
    int calls = 0;
    assert(++calls == 1);
    return calls;
}

#define NDEBUG 1
#include <assert.h>

static int disabled(void) {
    int calls = 0;
    assert(++calls == 1);
    return calls;
}

#undef NDEBUG
#include <assert.h>

static int restored(void) {
    int calls = 0;
    assert(++calls == 1);
    return calls;
}

int main(void) {
    if (enabled() != 1) return 1;
    if (disabled() != 0) return 2;
    if (restored() != 1) return 3;
#ifdef TRIGGER_FAILURE
    verify(1);
    return 4;
#else
    verify(0);
    return 0;
#endif
}
