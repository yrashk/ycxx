// N3096 6.5.2.1p1. Neither operand of the subscript has pointer type.
#include "api.h"
void bad(void *data, struct Sheet *sheet) {
    measure(data, sizeof(sheet->tail[0]));
}
//! error[ycxx]@4:37
//! error[gcc]@4:37
//! error[clang]@4:37
