#include "table.h"

static int calls;
static int offset(int input) {
    ++calls;
    return input + 11;
}
static int triple(int input) {
    ++calls;
    return input * 3;
}

int main(void) {
    Table table = {41, offset};
    if (invoke(&table, 7) != 18 || calls != 1) return 1;
    table.callback = triple;
    if (invoke(&table, -9) != -27 || calls != 2) return 2;
    table.callback = offset;
    if (invoke(&table, 2) != 13 || calls != 3) return 3;
    return table.value != 41;
}
