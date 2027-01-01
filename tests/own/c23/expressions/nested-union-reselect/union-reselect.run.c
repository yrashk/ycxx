// N3096 6.7.10. Reselecting a union member starts a fresh subaggregate.
// EXIT: 0
struct Pair { int x; int y; };
union Slot { struct Pair pair; int code; };
static union Slot slot = {.pair = {11, 13}, .code = 17, .pair.y = 19};

int main(void)
{
    if (slot.pair.x != 0) return 1;
    return slot.pair.y != 19;
}
