// N3096 6.5.2.1p1. An unevaluated index still needs integer type.
#include "api.h"
void bad(void *data, struct Sheet *sheet, int *index) {
    measure(data, sizeof(sheet->rows[index]));
}
//! error[ycxx]@4:37
//! error[gcc]@4:37
//! error[clang]@4:37
