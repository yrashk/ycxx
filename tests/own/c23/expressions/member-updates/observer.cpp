#include "machine.h"
extern "C" int measure(Machine *);
extern "C" int advance(Machine *);

int main() {
    Machine m{17, 3, 29};
    if (measure(&m) != 3553 || m.runs != 3) return 1;
    if (m.before != 17 || m.after != 29) return 2;
    if (advance(&m) != 4 || m.runs != 4) return 3;
    if (measure(&m) != 4664 || m.runs != 4) return 4;
    return m.before != 17 || m.after != 29;
}
