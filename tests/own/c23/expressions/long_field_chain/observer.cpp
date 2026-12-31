extern "C" {
#include "api.h"
}

int main() {
    Ledger row = {-17, 1, 2, 3, 4, 5, 31};
    if (fill(&row, 0x10002031dUL) != 58)
        return 1;
    if (row.wide != 0x10002031dUL || row.word != 0x2031dU)
        return 2;
    if (row.half != 0x31d || row.byte != 29 || row.first != 29)
        return 3;
    if (clear_fields(&row) != 0)
        return 4;
    if (row.first || row.byte || row.half || row.word || row.wide)
        return 5;
    return row.before != -17 || row.after != 31;
}
