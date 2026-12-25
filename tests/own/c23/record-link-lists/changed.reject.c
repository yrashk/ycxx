// N3220 6.2.7 and 6.7.7.2. The second definition drops const from head alone.
#include "links.h"
struct Index {
    int marker;
    const struct Item **slot, *head, *volatile *const tail, *last;
    int end;
};
//! error[ycxx]@3:8
//! error[gcc]@7:1
//! error[clang]@3:8
