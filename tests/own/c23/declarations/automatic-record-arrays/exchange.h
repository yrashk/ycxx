#include "api.h"

int exchange(int index) {
    Entry source[3], copy[3];
    struct Row saved[2];
    if (sizeof source != 3 * sizeof(Entry) || sizeof saved != 2 * sizeof(Row)) return 1;

    for (int i = 0; i < 3; ++i) {
        source[i].key = 7 + i;
        source[i].count = -11 - i;
        copy[i] = source[i];
    }
    saved[0] = source[index];
    saved[1] = copy[index];
    {
        Marker saved[1];
        saved[0].code = 31;
        if (sizeof saved != sizeof(Marker) || saved[0].code != 31) return 2;
    }
    if (inspect(source, copy, &copy[index], index)) return 3;
    if (source[index].key != 41 || copy[index].count != 43) return 4;
    if (source[index].count != -11 - index || copy[index].key != 7 + index) return 5;
    return saved[0].key != 7 + index || saved[1].count != -11 - index;
}
