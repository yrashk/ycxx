// N3096 6.2.1 and 6.5.4. The parameter hides the typedef name.
#include "api.h"
void bad(struct Envelope *p, int Packet) {
    touch((Packet *)p->context); //! error:20
}
