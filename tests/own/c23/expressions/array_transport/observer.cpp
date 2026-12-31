extern "C" {
#include "api.h"
}

static_assert(sizeof(Item) == 8);
static_assert(sizeof(Pair) == 16);
static_assert(sizeof(Triple) == 24);

extern "C" int observe(Pair small, Triple wide) {
    if (small.elements[0].x != -83 || small.elements[0].y != 29) return 1;
    if (small.elements[1].x != 67 || small.elements[1].y != -41) return 2;
    if (wide.elements[0].x != 103 || wide.elements[0].y != -137) return 3;
    if (wide.elements[1].x != 157 || wide.elements[1].y != 181) return 4;
    if (wide.elements[2].x != -199 || wide.elements[2].y != 227) return 5;
    small.elements[1].x = 7;
    wide.elements[2].y = -13;
    return small.elements[1].x != 7 || wide.elements[2].y != -13;
}

int main() {
    Pair small{{{-83, 29}, {67, -41}}};
    Triple wide{{{103, -137}, {157, 181}, {-199, 227}}};
    Pair a = copy_pair(small);
    Triple b = copy_triple(wide);
    small.elements[0].y = 5;
    wide.elements[1].x = -17;
    if (relay(a, b)) return 1;
    if (a.elements[1].x != 67 || b.elements[2].y != 227) return 2;
    a.elements[0].y = -11;
    b.elements[1].x = 19;
    return small.elements[0].y != 5 || wide.elements[1].x != -17;
}
