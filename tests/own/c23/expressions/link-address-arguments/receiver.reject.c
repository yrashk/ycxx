// N3220 6.5.3.3 and 6.5.3.4. The selected slot is const through this receiver.
#include "links.h"
int bad(const Entry *node, Entry *item) {
    return put(&node->left, item); //! error:16
}
