// N3096 6.5.2.1. The subscript cannot pair two pointers.
#include "api.h"
unsigned long bad(int *index) {
    static struct Row rows[] = {{5, "one"}};
    return sizeof rows[index];
}
//! error[ycxx]@5:23
//! error[gcc]@5:23
//! error[clang]@5:23
