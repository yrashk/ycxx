// [dcl.init.aggr]. Unnamed padding is not an aggregate element.
#include "api.h"
void bad() {
    Reading r{1, 2, 3, 4, 5}; //! error
}
