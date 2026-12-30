// N3096 6.5.2.3p2. The member must exist even when the operand is unevaluated.
#include "api.h"
void bad(void *data, struct Sheet *sheet) {
    measure(data, sizeof(sheet->columns[0]));
}
//! error[ycxx]@4:33
//! error[gcc]@4:31
//! error[clang]@4:33
