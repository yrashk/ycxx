// N3096 6.7.10 and N3220 6.7.11. A new designator can revisit a fixed field.
// EXIT: 0
#include "packet.h"
int main(void)
{
    struct Packet x = {.count = 9, .id = 11, 13};
    return x.id != 11 || x.count != 13;
}
