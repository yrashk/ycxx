// N3096 6.5.2.4. An unevaluated increment still needs a modifiable lvalue.
#include "api.h"
unsigned long bad(const int i) {
    static struct Row rows[] = {{7, "two"}};
    return sizeof(rows[i++]);
}
//! error[ycxx]@5:25
//! error[gcc]@5:25
//! error[clang]@5:25
