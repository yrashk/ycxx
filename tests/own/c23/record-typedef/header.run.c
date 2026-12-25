// N3096 7.21. Include the full standard header alongside an independent typedef.
#include <stddef.h>

typedef struct {
    unsigned int level;
    long double fraction;
} Reading;

#include <stddef.h>

int main(void) {
    int *p = NULL;
    return p != nullptr;
}
