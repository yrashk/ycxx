// N3096 6.2.7 and 6.5.2.2. The inner array hides a compatible outer array.
#include "records.h"
struct Other { int id; int cost; };
int bad(int count) {
    Ticket a[2], b[3];
    Pass *p;
    {
        struct Other b[3];
        p = choose(count, a, b); //! error:30
    }
    return 0;
}
