extern "C" {
#include "api.h"
}

int main() {
    // The unnamed zero-width field starts a new allocation unit before scale.
    static_assert(sizeof(Reading) == 12);
    if (reading_size() != sizeof(Reading)) return 1;
    Reading first{7, -128, 511, 255, -37};
    Reading second{2, 101, 257, 131, -491};
    if (read_first(&first) != -121 || read_first(&second) != 103) return 2;
    if (read_second(&first) != 729 || read_second(&second) != -103) return 3;
    return 0;
}
