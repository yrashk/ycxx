// [class.copy.assign]. The assignment operator takes a Packet.
#include "packet.h"
struct Other { int sequence; int weight; };
int invalid(Packet *out, const Other *source) {
    *out = source[0]; //! error
    return 0;
}
