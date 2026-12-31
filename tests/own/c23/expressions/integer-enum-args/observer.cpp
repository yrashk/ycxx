extern "C" {
#include "api.h"
}

static int calls;
static unsigned long bytes;
static unsigned char byte;
static unsigned int word;

extern "C" void reserve_bytes(unsigned long value) {
    ++calls;
    bytes = value;
}

extern "C" void encode(unsigned char small, unsigned int wide) {
    ++calls;
    byte = small;
    word = wide;
}

int main() {
    default_size();
    if (calls != 1 || bytes != sizeof(int) * 7) return 1;
    custom_size(11);
    if (calls != 2 || bytes != sizeof(int) * 11) return 2;
    narrowed(247);
    if (calls != 3 || byte != static_cast<unsigned char>(266) || word != 0u - 3211u) return 3;
    if (selected(1, 23) != 23 || calls != 4 || bytes != 7) return 4;
    if (selected(0, 29) != 30 || calls != 5 || bytes != 29) return 5;
    return 0;
}
