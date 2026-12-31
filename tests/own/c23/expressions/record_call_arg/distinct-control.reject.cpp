// [expr.call]. An unrelated aggregate cannot initialize the first parameter.
extern "C" {
#include "api.h"
struct Twin { int first; int last; };
Twin make_twin(int);
int bad(ReadPair read, int n) {
    return read(make_twin(n), 7); //! error
}
}
