// N3220 6.2.7 and 6.7.7.2. The second definition drops the inner pointer's const.
#include "node.h"
struct Node {
    struct Node **volatile previous;
    int marker;
};
//! error[ycxx]@3:8
//! error[gcc]@6:1
//! error[clang]@3:8
