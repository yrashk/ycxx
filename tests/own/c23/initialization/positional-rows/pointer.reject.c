// N3220 6.5.17.2 and 6.7.11. The second row requires an integer id.
#include "row.h"
int bad(int *p) {
    struct Row rows[] = {{4, 5}, {6, p}}; //! error:38
    return 0;
}
