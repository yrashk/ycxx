// N3096 6.3.2.3p3, 6.5.2.3p4, and 6.5.16.1p1-p2.
// PEER: observer.c
// EXIT: 0

#include "mailbox.h"

#define EMPTY_DESCRIPTION 0

int erase_label(MailboxRef box, int keep)
{
    if (box == 0)
        return 13;
    if (keep != 0)
        return 17;
    box->label = 0;
    return 31;
}

int erase_description(MailboxRef const box)
{
    if (box == 0)
        return 19;
    box->description = EMPTY_DESCRIPTION;
    return 37;
}

int erase_label_again(MailboxRef box)
{
    box->label = nullptr;
    return 41;
}
