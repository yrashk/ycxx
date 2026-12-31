// N3096 6.2.7 and 6.7.6.3. The definition changes the result's pointee qualification.
#include "api.h"
const Item *choose(Item *);
struct Frame *choose(struct Frame *source) { //! error:15
    return source;
}
