#include "outer.h"

extern "C" int complete_struct();
extern "C" int complete_union();
extern "C" int visible(Packet *);
extern "C" int siblings(int);

struct NodeLayout { int key; int value; };
union StateLayout { int first; int second; };

int main()
{
    Packet item = {13, 23};
    if (complete_struct() != sizeof(NodeLayout)) return 1;
    if (complete_union() != sizeof(StateLayout)) return 2;
    if (visible(&item) != 23) return 3;
    return siblings(29) != 29;
}
