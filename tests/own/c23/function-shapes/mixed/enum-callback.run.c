// N3096 6.2.1 and 6.2.2. The function declaration hides only the inner use.
// PEER: enum-provider.c
// EXIT: 0
enum { pick = 7 };
int main(void)
{
    if (pick != 7) return 1;
    {
        int pick(void), (*slot)();
        slot = pick;
        if (slot() != 31) return 2;
    }
    static int restored = pick;
    if (restored != 7) return 3;
    return pick != 7;
}
