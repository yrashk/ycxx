#include "outer.h"
extern "C" int recursive_size();
extern "C" int pair_value(int);
extern "C" int union_value(int);
extern "C" int restored(int);
extern "C" int local_size();

struct NodeLayout { int key; NodeLayout *next; };
union PacketLayout { int code; int alias; };

int main()
{
    if (recursive_size() != sizeof(NodeLayout)) return 1;
    if (pair_value(13) != 18 || pair_value(-19) != -14) return 2;
    if (union_value(-23) != -23) return 3;
    if (restored(29) != 29 + sizeof(PacketLayout) + sizeof(Packet)) return 4;
    if (local_size() != 3 * sizeof(int)) return 5;
    return 0;
}
