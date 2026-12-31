extern "C" {
#include "api.h"
}

int main() {
    Record r{17, 0, 0, 0, 29};
    stamp(&r, -4294967301L, -8589934599LL, 0x8000000100000003ULL);
    if (r.access != -4294967301L || r.debt != -8589934599LL || r.total != 0x8000000100000003ULL)
        return 1;
    advance(&r, 6);
    if (r.access != -4294967295L || r.debt != -8589934605LL || r.total != 0x8000000100000009ULL)
        return 2;
    stamp(&r, 4294967303L, 8589934601LL, 0xfffffffffffffffeULL);
    advance(&r, 5);
    if (r.access != 4294967308L || r.debt != 8589934596LL || r.total != 3)
        return 3;
    return r.before != 17 || r.after != 29;
}
