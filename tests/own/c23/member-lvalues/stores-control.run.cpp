// [expr.ref], [expr.assign] and [stmt.expr]. The guards surround six sequenced stores.
#include "stores.h"

int main() {
    char text[] = "open";
    Ledger row{5, text, 7, 11, text, 13, 17};
    if (update_ledger(&row, 1) != 13 || row.rank != 5 || row.spare != text) return 1;
    if (update_ledger(&row, 0) != 29 || row.rank != 61 || row.spare != nullptr) return 2;
    if (row.flags != 0x80000007U || row.serial != 0x10000000BUL) return 3;
    return row.label != nullptr || row.seal != 13 || row.monitor != 17;
}
