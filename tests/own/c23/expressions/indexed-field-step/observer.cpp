extern "C" {
#include "api.h"
}

int main() {
    constexpr unsigned char maximum = static_cast<unsigned char>(-1);
    Meter data[] = {{31, 11, 7, 51}, {32, -7, maximum, 52}, {33, 13, 0, 53},
                    {34, 19, 9, 54}, {35, -23, 12, 55}};
    if (adjust(data, 1)) return 1;
    if (data[0].level != 11 || data[1].level != -6 || data[2].level != 14 ||
        data[3].level != 18 || data[4].level != -24) return 2;
    if (wrap(data)) return 3;
    if (data[0].ticks != 7 || data[1].ticks != 0 || data[2].ticks != maximum ||
        data[3].ticks != 9 || data[4].ticks != 12) return 4;
    for (int i = 0; i < 5; ++i)
        if (data[i].label != 31 + i || data[i].guard != 51 + i) return 5;
    if (local_steps()) return 6;
    return 0;
}
