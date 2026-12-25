// N3220 6.7.3.2 and 6.7.7.2p1-2. Splitting the list preserves both pointer qualifications.
#include "window.h"
struct Window {
    unsigned char tag;
    const Octet *const first;
    const Octet *volatile last;
    unsigned char end;
};
