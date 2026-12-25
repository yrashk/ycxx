// N3096 6.2.4p5-6 and 6.7.10p11. Each object has its own lifetime and remains unread.
// EXIT: 41
#include "link.h"

int main(void) {
    struct Link root;
    struct Link first;
    struct Link last;
    return 41;
}
