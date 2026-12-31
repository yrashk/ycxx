// N3096 6.7.10. The unnamed bits cannot consume a positional initializer.
// FLAGS: -pedantic-errors
#include "api.h"
struct Stamp extra = {1, 2, 3, 4, 5}; //! error:35
