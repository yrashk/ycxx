// [expr.pre.incr] and [expr.post.incr]. The prefix result designates the member.
#include "machine.h"
int main() {
    Machine m{17, 3, 29};
    int *p = &++m.runs;
    if (p != &m.runs || *p != 4) return 1;
    int old = m.runs--;
    return old != 4 || *p != 3;
}
