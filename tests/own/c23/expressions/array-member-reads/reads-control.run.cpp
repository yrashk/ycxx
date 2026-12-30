// [expr.ref], [conv.array], [expr.sub]. Bind a reference to the selected row.
#include "table.h"

int main() {
    const Table t = {11, {{2, 4, 6}, {9, 7, 5, 3, 211}}, {-7, 3, 5}};
    const Table *p = &t;
    int index = 1;
    const unsigned char (&row)[5] = p->codes[index++];
    if (index != 2 || row[4] != 211) return 1;
    return t.weights[0] != -7;
}
