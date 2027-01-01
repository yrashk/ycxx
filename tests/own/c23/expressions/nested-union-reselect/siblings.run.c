// N3096 6.7.10. Both designators select fields of the same active member.
// EXIT: 0
struct Pair { int x; int y; };
union Slot { struct Pair pair; int code; };
static union Slot slot = {.pair.x = 11, .pair.y = 13};

int main(void)
{
    if (slot.pair.x != 11) return 1;
    return slot.pair.y != 13;
}
