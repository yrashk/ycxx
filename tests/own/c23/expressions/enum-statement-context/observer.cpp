extern "C" {
#include "api.h"
}

static int calls;
static int last;

extern "C" Result obtain(int code) {
    ++calls;
    last = code;
    return code < 0 ? Error : Success;
}

int main() {
    int target = 71;
    if (size_result(-5) != 0UL - 17UL || calls != 1 || last != -5) return 1;
    if (size_result(11) != 37 || calls != 2 || last != 11) return 2;
    if (small_result(-7) != static_cast<unsigned char>(-17) || calls != 3 || last != -7) return 3;
    if (small_result(13) != 37 || calls != 4 || last != 13) return 4;
    if (pointer_result(-23, &target) != nullptr || calls != 5 || last != -23) return 5;
    return pointer_result(19, &target) != &target || calls != 6 || last != 19;
}
