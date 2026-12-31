// N3096 6.2.1, 6.6 and 6.7.10. A parameter hides the index enumerator.
#include "api.h"
enum { Last = 2 };
void bad(int Last) {
    static struct Entry rows[] = {
        [Last] = {19} //! error:10
    };
}
