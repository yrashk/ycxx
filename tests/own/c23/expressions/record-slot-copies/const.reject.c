// N3096 6.3.2.1, 6.5.2.3 and 6.5.16. The enclosing const reaches the element.
#include "box.h"
int bad(const struct Box *box, struct Pair *src) {
    box->slots[1] = src[0]; //! error:19
    return 0;
}
