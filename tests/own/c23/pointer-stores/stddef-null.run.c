// N3096 7.21p4. NULL is a null pointer constant regardless of its spelling.
#include <stddef.h>

static int empty(const int *p) {
    return p == NULL;
}

int main(void) {
    int *const fixed = NULL;
    if (fixed != nullptr)
        return 1;
    if (!empty(NULL))
        return 2;
    return 0;
}
