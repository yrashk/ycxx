#include "buffer.h"
extern "C" int *first(Buffer *);
int main()
{
    Buffer b{17, {2, 3, 5}, {7, 11, 13}, 19};
    int *a = first(&b);
    if (a != &b.items[0]) return 1;
    a[0] = 23;
    a[2] = 29;
    if (b.items[0] != 23 || b.items[1] != 3 || b.items[2] != 29) return 2;
    return b.prefix != 17 || b.frozen[0] != 7 || b.tail != 19;
}
