#include "range.h"

// WG14 N3096 6.5.2.1, 6.8.5.3, 6.9.1.
int range_maximum(const int *values, unsigned count) {
    int result = values[0];
    for (unsigned i = 1; i < count; ++i) {
        if (values[i] > result)
            result = values[i];
    }
    return result;
}
