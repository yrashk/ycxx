#include "api.h"

int inspect(Row *source, Entry *copy, struct Row *selected, int index) {
    if (source == copy || selected != copy + index) return 1;
    for (int i = 0; i < 3; ++i) {
        if (source[i].key != 7 + i || source[i].count != -11 - i) return 2;
        if (copy[i].key != 7 + i || copy[i].count != -11 - i) return 3;
    }
    source[index].key = 41;
    selected->count = 43;
    return 0;
}
