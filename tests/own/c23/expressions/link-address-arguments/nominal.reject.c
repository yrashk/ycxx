// N3220 6.2.7 and 6.5.3.3. The local stores a pointer to a different record.
#include "links.h"
struct Other;
int bad(Entry *item) {
    struct Other *local;
    return put(&local, item); //! error:16
}
