// N3096 6.7.10 and 6.5.16.1. A pointer cannot initialize an enum.
#include "api.h"
int *lookup(int);
int bad(int input) {
    Reply response = lookup(input);
    return 0;
}
//! error[ycxx]@5:22
//! error[gcc]@5:22
//! error[clang]@5:11
