#include "tags.h"
extern "C" int restore_struct(int);
extern "C" int restore_union(int);
extern "C" int opaque(int);

int main()
{
    if (restore_struct(7) != 8 + sizeof(Packet)) return 1;
    if (restore_union(11) != 13 + sizeof(Flag)) return 2;
    return opaque(17) != 17;
}
