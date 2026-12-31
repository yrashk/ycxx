extern "C" {
#include "api.h"
}

static int calls;

extern "C" int examine(Label *table, int key) {
    ++calls;
    if (key != 25 || table[0].code != 0U - 3U)
        return 1;
    if (table[1].code != 24 || table[2].code != 25)
        return 2;
    if (!table[0].name || table[0].name[0] != 'l')
        return 3;
    if (!table[1].name || table[1].name[0] != 'h')
        return 4;
    if (!table[2].name || table[2].name[0] != 'g')
        return 5;
    return 0;
}

int main() {
    int result = labels();
    if (result)
        return result;
    return calls != 1;
}
