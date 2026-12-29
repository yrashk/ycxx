// N3096 6.3.2.1 and 6.5.16. Select a modifiable element to assign a record.
#include "box.h"
int bad(struct Box *box, const struct Box *src) {
    box->slots = src->slots; //! error
    return 0;
}
