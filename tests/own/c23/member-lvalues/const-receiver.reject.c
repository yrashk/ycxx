#include "mailbox.h"

typedef const Mailbox *ConstMailboxRef;

int erase_const(ConstMailboxRef box)
{
    box->label = 0;
    return 43;
}
//! error[ycxx]@7:10
//! error[gcc]@7:16
//! error[clang]@7:16
