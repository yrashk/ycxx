extern "C" {
#include "api.h"
}

static bool matches(const char *s, const char *expected) {
    return s && s[0] == expected[0] && s[1] == expected[1] &&
           s[2] == expected[2] && !s[3];
}

int main() {
    const char *last = color(21);
    if (!matches(last, "ash") || !matches(color(14), "tan"))
        return 1;
    if (!matches(sound(14), "tap") || !matches(sound(6), "pop"))
        return 2;
    if (sound(21) || color(-1))
        return 3;
    if (!matches(color(6), "red") || color(21) != last)
        return 4;
    return 0;
}
