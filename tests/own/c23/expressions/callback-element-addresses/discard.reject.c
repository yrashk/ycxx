// N3220 6.5.3.3 and 6.5.17.2. The element retains the pointed-to qualifier.
#include "row.h"
typedef int (*Update)(struct Row *);
int bad(const struct Row *p, Update update) {
    return update(&p[1]); //! error:19
}
