// N3096 6.5.2.3, 6.5.2.4 and 6.5.3.4. The postfix expression binds first.
#include "api.h"
unsigned long bytes(const struct Block *p) {
    return sizeof p++->words;
}
