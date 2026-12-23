#include "mailbox.h"

int erase_unknown(MailboxRef box)
{
    box->missing = nullptr;
    return 59;
}
//! error[ycxx]@5:10
//! error[gcc]@5:8
//! error[clang]@5:10
