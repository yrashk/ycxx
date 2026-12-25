// [conv.qual]. The intermediate pointer would have to be const.
#include "links.h"
int publish(const Entry **slot);
int bad(Entry *node) {
    return publish(&node->left); //! error
}
