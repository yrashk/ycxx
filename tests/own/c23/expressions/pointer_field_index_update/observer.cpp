extern "C" {
#include "api.h"
}

int main() {
    constexpr unsigned char maximum = static_cast<unsigned char>(-1);
    unsigned char bytes[] = {5, maximum, 11, 13};
    int words[] = {17, 19, -23, 29};
    Counters c{bytes, 31, words};
    if (post_up(&c, 2) != -23 || words[2] != -22) return 1;
    if (pre_down(&c, 3) != 28 || words[3] != 28) return 2;
    if (pre_up(&c, 1) != 0 || bytes[1] != 0) return 3;
    if (post_down(&c, 1) != 0 || bytes[1] != maximum) return 4;
    if (advance(&c, 1) != 3 || words[1] != 20 || bytes[2] != 10) return 5;
    if (words[0] != 17 || bytes[0] != 5 || bytes[3] != 13) return 6;
    return c.bytes != bytes || c.words != words || c.marker != 31;
}
