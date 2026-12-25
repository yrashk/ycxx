// N3220 6.2.1 and 6.5.2. The nested list precedes the declaration of Later.
#include "packet.h"
int bad(void) {
    struct Packet p = {Idle, {Later}, {1, 2}, 9}; //! error:31
    return inspect(&p, 1);
}
enum Additional { Later = 3 };
