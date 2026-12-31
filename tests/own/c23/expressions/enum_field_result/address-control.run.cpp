// [expr.ass] and [expr.unary.op]. Assignment yields an lvalue in C++.
// EXIT: 0
#include "api.h"

int main() {
    Channel item{17, Idle, 31};
    State *destination = &(item.status = Ready);
    return destination != &item.status || *destination != Ready;
}
