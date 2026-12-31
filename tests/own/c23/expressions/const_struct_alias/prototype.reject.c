// N3096 6.2.7 and 6.7.6.3. Redeclaring with a mutable pointee changes the prototype.
#include "api.h"
const struct Gauge *forward(struct Gauge *source); //! error:21
