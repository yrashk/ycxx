// [conv.qual] and [stmt.return]. Returning a pointer cannot remove pointee const.
#include "api.h"
Frame *bad(const Item *const *link) {
    const Item *result = *link;
    return result; //! error
}
