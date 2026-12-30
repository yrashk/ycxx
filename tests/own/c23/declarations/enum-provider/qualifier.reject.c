// N3096 6.7.6.3. The qualification of the pointed-to structure is significant.
#include "api.h"
Reading inspect(struct Tank *tank) { return stalled; } //! error:9
