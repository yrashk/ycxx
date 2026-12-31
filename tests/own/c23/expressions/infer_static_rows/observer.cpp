extern "C" {
#include "api.h"
}

static Item *first;
static int calls;

extern "C" int examine(Item *items, unsigned long bytes) {
    ++calls;
    if (bytes != 3 * sizeof(Item))
        return 1;
    if (items[0].number != 41 || items[1].number != 19 || items[1].label)
        return 2;
    const char *a = items[0].label;
    const char *b = items[2].label;
    if (!a || a[0] != 'u' || a[1] != 'p' || a[2])
        return 3;
    if (!b || b[0] != 'i' || b[1] != 'n' || b[2])
        return 4;
    if (calls == 1) {
        if (items[2].number != -8)
            return 5;
        first = items;
        items[2].number = 56;
    } else if (items != first || items[2].number != 56) {
        return 6;
    }
    return 0;
}

int main() {
    int result = sample();
    if (result)
        return result;
    result = sample();
    if (result)
        return result;
    return calls != 2;
}
