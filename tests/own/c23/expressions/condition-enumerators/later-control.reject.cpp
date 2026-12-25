// [basic.scope.pdecl]. End is declared after the function body.
#include "range.h"
void bad(int *out) {
    for (int i = 0; i <= End; ++i) *out = i; //! error
}
enum Extra { End = 7 };
