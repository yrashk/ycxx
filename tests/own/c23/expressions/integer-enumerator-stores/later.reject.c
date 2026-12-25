// N3220 6.2.1 and 6.5.2. Later is declared after the assignment.
#include "action.h"
int bad(int *out) {
    *out = Later; //! error:12
    return 0;
}
enum Extra { Later = 7 };
