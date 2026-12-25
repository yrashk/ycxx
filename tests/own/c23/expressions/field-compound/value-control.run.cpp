// [expr.assign] and [expr.unary.op]. The result designates the member itself.
#include "machine.h"
int main() {
    Machine m{17, 5, 29};
    Machine *p = &m;
    int *result = &(p->total += -7);
    if (result != &m.total || *result != -2) return 1;
    if (((*p).total /= 2U) != 2147483647 || m.total != 2147483647) return 2;
    return m.before != 17 || m.after != 29;
}
