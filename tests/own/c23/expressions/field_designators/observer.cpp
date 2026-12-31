extern "C" {
#include "api.h"
}

static int calls;

extern "C" int inspect_ranges(Range *local, Range *literal) {
    ++calls;
    int expected = calls == 1 ? 43 : -29;
    if (!local || !literal || local == literal)
        return 1;
    if (local->low != -7 || local->high != expected || local->step || local->limit != 53)
        return 2;
    if (literal->low || literal->high != expected || literal->step != -19 || literal->limit)
        return 3;
    return 0;
}

int main() {
    int result = submit(43);
    if (result)
        return result;
    result = submit(-29);
    if (result)
        return result;
    return calls != 2;
}
