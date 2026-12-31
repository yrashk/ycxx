// N3096 6.5.2.2 and 6.5.16.1. An enum parameter is not a null pointer constant.
#include "api.h"
void edit(int *);
void bad(Speed speed) {
    edit(speed); //! error:10
}
