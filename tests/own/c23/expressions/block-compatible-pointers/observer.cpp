extern "C" {
#include "api.h"
}

int main()
{
    Pair a = {3, 5};
    Pair b = {7, 11};
    if (initialize(&a, 13) != 18 || a.x != 13 || a.y != 5) return 1;
    if (assign(&b, 17) != 24 || b.x != 7 || b.y != 17) return 2;
    if (read_only(&a) != 8 || read_only(&b) != -10) return 3;
    if (assign(&a, -23) != -10 || a.y != -23) return 4;
    return read_only(&a) != 36 || read_only(&b) != -10;
}
