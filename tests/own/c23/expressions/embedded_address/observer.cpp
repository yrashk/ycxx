extern "C" {
#include "api.h"
}

static Console panel{11, {13, 17}, {13, 17}, 23};
static int calls;
static bool failed;

extern "C" void turn(Dial *dial, int value) {
    ++calls;
    if (dial != &panel.right) failed = true;
    else dial->setting = value;
}

extern "C" void reset(void *dial) {
    ++calls;
    if (dial != &panel.left) failed = true;
    else static_cast<Dial *>(dial)->setting = 0;
}

extern "C" int inspect(const Dial *left, const void *right) {
    ++calls;
    return left == &panel.left && right == &panel.right;
}

int main() {
    if (!check(&panel) || calls != 1) return 1;
    change(&panel, -31);
    if (failed || calls != 3 || panel.left.setting != 0 || panel.right.setting != -31) return 2;
    if (panel.left.label != 13 || panel.right.label != 13) return 3;
    return panel.before != 11 || panel.after != 23;
}
