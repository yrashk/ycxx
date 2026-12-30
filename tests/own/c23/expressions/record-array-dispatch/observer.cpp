extern "C" {
#include "records.h"
}

static unsigned expected;
static int calls;
static int checks;
static const Ticket *input;
static Ticket *output;
static Badge *left;
static Badge *right;

extern "C" Ticket *choose(unsigned count, const Ticket *a, Ticket *b) {
    ++calls;
    input = a;
    output = b;
    if (count != expected || a == b || a[0].id != 17 || b[0].id != 29) return nullptr;
    b[1].cost = 43;
    return b + 1;
}

extern "C" int check(const Ticket *result, const Ticket *a, Ticket *b) {
    ++checks;
    return a != input || b != output || result != b + 1;
}

extern "C" Badge *reserve(unsigned count, Badge *a, Badge *b) {
    ++calls;
    left = a;
    right = b;
    return count == expected ? a + 1 : nullptr;
}

extern "C" int verify(Badge *result, Badge *a, Badge *b) {
    ++checks;
    return a == b || a != left || b != right || result != a + 1;
}

int main() {
    expected = 2;
    if (dispatch(2) || calls != 1 || checks != 1) return 1;
    expected = -3u;
    if (dispatch(-3) || calls != 2 || checks != 2) return 2;
    expected = 7;
    if (issue(7) || calls != 3 || checks != 3) return 3;
    return 0;
}
