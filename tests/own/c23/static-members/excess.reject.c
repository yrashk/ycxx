// N3096 6.7.10. The last member has no positional successor.
#include "entry.h"
struct Entry bad = {.link = 0, 9}; //! error:32
