// [dcl.init.aggr]. C++ can designate only the final active union member.
// EXIT: 0
struct Pair { int x; int y; };
union Slot { struct Pair pair; int code; };
static union Slot slot = {.pair = {.y = 19}};

int main(void)
{
    if (slot.pair.x != 0) return 1;
    return slot.pair.y != 19;
}
