// N3096 6.5.2.2p2. Passing the address alone omits the required copy.
#include "api.h"
int check(Entry item) {
    return receive(&item); //! error
}
