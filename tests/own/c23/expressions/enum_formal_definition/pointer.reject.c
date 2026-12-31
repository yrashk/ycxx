// N3096 6.7.6.3. The definition changes a value parameter into a pointer parameter.
#include "api.h"
int apply(Band);
int apply(int *level) { //! error:5
    return 0;
}
