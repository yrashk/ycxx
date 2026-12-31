// [basic.stc.static] and [class.union]. Use only the first active member in each union.
union Counter { int count; unsigned int flags; };
union Mask { unsigned int flags; int count; };
typedef Mask Slot;

int first()
{
    static Counter state = {13};
    int old = state.count;
    state.count = -19;
    return old;
}

unsigned int second()
{
    static Slot state = {23};
    unsigned int old = state.flags;
    state.flags = 29;
    return old;
}

unsigned int local(unsigned int n)
{
    Slot state = {n};
    unsigned int old = state.flags;
    state.flags = 31;
    return old;
}

int main()
{
    if (first() != 13 || second() != 23) return 1;
    if (local(37) != 37 || local(41) != 41) return 2;
    return second() != 29 || first() != -19;
}
