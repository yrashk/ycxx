// N3096 6.3.2.3 and 6.5.16.1. The peer owns the extern pointer and counts both calls.
// PEER: supply.c
// EXIT: 0
struct Pair { int x; int y; };
extern struct Pair *slot;
struct Pair *other;
void *request(unsigned long);
struct Pair *typed(void);
int verify(void);

int main(void)
{
    slot = request(sizeof(struct Pair) + 64);
    if (!slot) return 1;
    other = slot;
    slot = typed();
    if (!slot) return 2;
    if (verify()) return 3;
    slot = 0;
    return slot != 0;
}
