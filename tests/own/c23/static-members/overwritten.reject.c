// N3096 6.2.1 and 6.7.10. A later clause cannot repair an undeclared identifier.
#include "entry.h"
struct Entry bad = {.key = missing, .key = 3}; //! error:28
