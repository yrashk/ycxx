// N3096 6.2.4, 6.3.2.1 and 6.5.3.2. Taking each address leaves the stored value unread.
// PEER: provider.cpp
// EXIT: 0
#include "ticket.h"

int main(void) {
    struct Ticket first;
    struct Ticket second;
    return inspect(&first, &second, &((first)), &(second));
}
