extern "C" {
#include "api.h"
}

int main() {
    if (strip_alignment() != alignof(Strip) || band_alignment() != alignof(int))
        return 1;
    if (overlay_alignment() != alignof(Overlay) || data_alignment() != alignof(long long))
        return 2;
    return 0;
}
