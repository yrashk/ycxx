// N3096 6.5.16.1 and 6.8.6.4. A scalar literal cannot initialize a structure result.
#include "api.h"
struct Interval bad(int n) {
    return (int){n}; //! error:12
}
