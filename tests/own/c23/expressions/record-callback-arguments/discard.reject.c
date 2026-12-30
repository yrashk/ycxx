// N3096 6.5.2.2 and 6.5.16.1. Copying a const value is valid but the pointer must allow writes.
#include "api.h"
int bad(Report report, const struct Event value) {
    return report(value, &value); //! error:26
}
