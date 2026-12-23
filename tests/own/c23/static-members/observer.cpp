#include "entry.h"
extern "C" {
extern int prior;
extern Entry vacant, ordered, resumed, linked, cleared;
}

int main() {
    if (vacant.key || vacant.flags || vacant.stamp || vacant.link) return 1;
    if (ordered.key != 13 || ordered.flags != 2 || ordered.stamp || ordered.link) return 2;
    if (resumed.key != -7 || resumed.flags != 0x80000001U ||
        resumed.stamp != 0x100000009UL || resumed.link) return 3;
    if (linked.key || linked.flags != 7 || linked.stamp || linked.link != &prior) return 4;
    if (*linked.link != 41) return 5;
    if (cleared.key || cleared.flags || cleared.stamp != 11 || cleared.link) return 6;
    return 0;
}
