// N3096 6.2.7 and 6.5.2.2p2. The callback expects Pair even if Twin has the same layout.
#include "api.h"
struct Twin { int first; int last; };
struct Twin make_twin(int);
int bad(ReadPair read, int n) {
    return read(make_twin(n), 7);
}
//! error@6:17
