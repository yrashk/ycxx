extern "C" {
#include "api.h"
}

int main() {
    Switches row{true, false, true, true};
    if (switches_size() != sizeof(Switches)) return 1;
    if (read_active(&row) != 0 || promoted(&row) != 6) return 2;

    // Even inputs distinguish conversion to bool from keeping just bit zero.
    change(&row, 42, 0);
    if (!row.active || row.armed || !row.guard || !row.sticky) return 3;
    if (read_active(&row) != 1 || promoted(&row) != 5) return 4;
    change(&row, -8, 256);
    if (!row.active || !row.armed || promoted(&row) != 7) return 5;
    change(&row, 0, -62);
    if (row.active || !row.armed || read_active(&row) != 0) return 6;
    return !row.guard || !row.sticky || promoted(&row) != 6;
}
