extern "C" {
#include "api.h"
}

int main() {
    if (mismatch() != 1) return 1;
    if (unsigned_code(0) != 0u - 13u || unsigned_code(1) != 21) return 2;
    if (byte_code(0) != static_cast<unsigned char>(-13) || byte_code(1) != 21) return 3;
    if (signed_code(0) != -13 || signed_code(1) != 21) return 4;
    if (hidden(43) != 43 || hidden(-29) != -29) return 5;
    return empty_pointer() != nullptr;
}
