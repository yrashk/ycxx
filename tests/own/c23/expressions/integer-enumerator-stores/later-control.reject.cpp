// [basic.scope.pdecl]. Later is declared after the assignment.
#include "action.h"
int bad(int *out) {
    *out = Later; //! error
    return 0;
}
enum Extra { Later = 7 };
