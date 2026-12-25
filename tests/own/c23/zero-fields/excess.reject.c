// N3096 6.7.10. Empty aggregate clauses consume all three array fields.
#include "batch.h"
struct Batch extra = {1, {}, {}, {}, 2UL, 3}; //! error:43
