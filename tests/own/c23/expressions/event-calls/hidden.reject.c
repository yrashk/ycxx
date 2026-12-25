// N3096 6.2.1 and 6.5.2.2p2. The inner name denotes a pointer.
#include "api.h"
int check(Entry item) {
    {
        Entry *item = nullptr;
        return receive(item, item); //! error:30
    }
}
