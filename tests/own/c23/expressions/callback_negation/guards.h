#include "api.h"

int allow(Check cb, int value) {
    if (!cb || !cb(value))
        return 17;
    return 23;
}

int fallback(Check cb, int value) {
    if (!cb && probe(value))
        return 31;
    return 41;
}
