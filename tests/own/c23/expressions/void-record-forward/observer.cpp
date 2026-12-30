extern "C" {
#include "api.h"
}

static Bin *expected;
static int picks;
static int stamps;
static bool failed;

extern "C" Bin *pick_bin(int index, Bin *base) {
    ++picks;
    if (index != (picks == 1 ? 2 : 1) || stamps != picks - 1 || !base) {
        failed = true;
        return nullptr;
    }
    expected = &base[index];
    expected->label = 103 + index;
    return expected;
}

extern "C" void stamp(Bin *chosen, int value) {
    ++stamps;
    if (failed || !chosen || chosen != expected || picks != stamps ||
        chosen->label != (stamps == 1 ? 105 : 104) ||
        value != (stamps == 1 ? 43 : stamps == 2 ? 67 : 71))
        failed = true;
    expected = nullptr;
}

int main() {
    dispatch();
    if (failed || picks != 1 || stamps != 1) return 1;
    nested();
    if (failed || picks != 2 || stamps != 2) return 2;
    conditional(1, 68);
    if (failed || picks != 2 || stamps != 2) return 3;
    conditional(0, 68);
    return failed || picks != 3 || stamps != 3;
}
