struct Pair { int x; int y; };
struct Pair *slot;

void clear(struct Pair *p)
{
    struct Pair *slot = p;
    slot = 0;
}

int main(void)
{
    struct Pair pair = {11, 13};
    slot = &pair;
    clear(slot);
    return slot != &pair;
}
