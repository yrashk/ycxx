// N3096 6.2.7, 6.5.2.2p2 and 6.7.8p3. Identical fields do not unify different tags.
#include "api.h"
struct Other { int channel; int value; };
void consume(struct Other *);
void bad(void) {
    Sample current;
    current.channel = 3;
    current.value = 13;
    consume(&current); //! error:13
}
