// N3096 6.5.2.2p2 and 6.5.16.1. The tags differ despite identical fields.
#include "api.h"
struct Other { int time; int delta; };
int check(Entry *source) {
    struct Other item = {17, -5};
    return receive(source, item); //! error:28
}
