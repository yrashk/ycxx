extern "C" {
#include "api.h"
}

static int calls;

extern "C" int report(unsigned long bytes, unsigned long first,
                      unsigned long indexed, int index) {
    ++calls;
    if (bytes != 3 * sizeof(Row))
        return 1;
    if (first != sizeof(Row))
        return 2;
    if (indexed != first)
        return 3;
    if (index != 1)
        return 4;
    return 0;
}

int main() {
    int result = measure();
    if (result)
        return result;
    return calls != 1;
}
