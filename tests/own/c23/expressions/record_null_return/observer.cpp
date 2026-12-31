extern "C" {
#include "api.h"
}

int main() {
    if (named_zero() != nullptr) return 1;
    if (named_null() != nullptr) return 2;
    if (anonymous_zero() != nullptr) return 3;
    return anonymous_null() != nullptr;
}
