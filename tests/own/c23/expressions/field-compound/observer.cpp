#include "machine.h"
extern "C" int add(Machine *, int);
extern "C" int halve(Machine *);

int main() {
    Machine m{17, 5, 29};
    if (add(&m, -7) != -2 || m.total != -2) return 1;
    if (m.before != 17 || m.after != 29) return 2;
    if (halve(&m) != 2147483647 || m.total != 2147483647) return 3;
    if (halve(&m) != 1073741823 || m.total != 1073741823) return 4;
    return m.before != 17 || m.after != 29;
}
