// [dcl.link] and [dcl.type.elab]. The C provider sees the same pointer and function name.
// PEER: provider.c
#include "pending.h"

int main() {
    Pending item{41};
    return pending_snapshot(&item) != 42;
}
