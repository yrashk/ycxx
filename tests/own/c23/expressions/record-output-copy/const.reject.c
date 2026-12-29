// N3096 6.3.2.1 and 6.5.16. The pointed-to object is const.
#include "packet.h"
int invalid(const struct Packet *out, const struct Packet *source) {
    *out = source[0]; //! error:10
    return 0;
}
