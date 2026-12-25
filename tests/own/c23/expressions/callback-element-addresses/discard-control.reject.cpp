// [conv.qual]. The indexed element is const.
#include "row.h"
typedef int (*Update)(Row *);
int bad(const Row *p, Update update) {
    return update(&p[1]); //! error
}
