// N3096 6.2.7 and 6.7.6.3. The second declaration changes the function result to a pointer.
#include "api.h"
int *compute(struct Job *); //! error:6
