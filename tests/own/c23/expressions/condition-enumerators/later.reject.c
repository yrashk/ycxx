// N3220 6.2.1 and 6.5.2. The later enumerator is not visible here.
#include "range.h"
void bad(int *out) {
    for (int i = 0; i <= End; ++i) *out = i; //! error:26
}
enum Extra { End = 7 };
