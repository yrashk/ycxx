#include "api.h"

// These targets give the two enums different compatible integer types.
static_assert(_Generic(inspect(nullptr), int: 1, default: 0));
static_assert(_Generic(measure(0), unsigned int: 1, default: 0));
static_assert(_Generic(decode(0), int: 1, default: 0));

int main(void) {
    struct Tank low = {0};
    struct Tank high = {7};
    long long first = inspect(&low);
    long long second = inspect(&high);
    if (first != -9 || second != 12) return 1;
    if (decode(-5) != -5 || decode(8) != 8) return 2;
    if (measure(0) != 0 || measure(60) != 60) return 3;
    return measure(37) != 37;
}
