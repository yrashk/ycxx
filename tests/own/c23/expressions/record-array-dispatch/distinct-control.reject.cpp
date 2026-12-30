// [expr.call]. An unrelated pointer cannot bind to Ticket *.
#include "records.h"
struct Other { int id; int cost; };
int bad(int count) {
    Ticket a[2];
    Other b[3];
    Pass *p;
    p = choose(count, a, b); //! error
    return 0;
}
