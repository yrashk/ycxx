// N3096 6.2.7 and 6.5.2.2. The two tags name distinct record types.
#include "api.h"
struct Copy { int code; int guard; };
void consume(struct Copy *);
void bad(void) {
    struct Ticket local;
    consume(&local); //! error:13
}
