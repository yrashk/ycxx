// N3096 6.5.2.5 and 6.7.8. A synonym of a tagless type can name an empty literal.
#include "api.h"
int cleared(void) {
    return (Threshold){}.value;
}
