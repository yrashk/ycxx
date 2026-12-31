static union Slot *left;
static Slot *right;
static int counts;
static int masks;
static int locals;
static int copies;
static int expected;

int inspect_count(Slot *p)
{
    if (++counts == 1) {
        if (p->count != 13) return 1;
        left = p;
        p->count = -19;
        return 0;
    }
    return p != left || p->count != -19;
}

int inspect_flags(union Slot *p)
{
    if (++masks == 1) {
        if (p == left || p->flags != (unsigned int)-7) return 1;
        right = p;
        p->flags = 23;
        return 0;
    }
    return p != right || p->flags != 23;
}

int inspect_local(union Slot *p)
{
    ++locals;
    if (p == left || p == right || p->flags != (unsigned int)expected) return 1;
    p->flags = 29;
    return 0;
}

int inspect_copy(Slot *p)
{
    ++copies;
    if (p == left || p == right || p->count != expected) return 1;
    p->count = 31;
    return 0;
}

int main(void)
{
    if (first() || second() || !left || !right) return 1;
    expected = -37;
    if (local(expected) || copy(expected)) return 2;
    if (local(expected) || copy(expected)) return 3;
    expected = 41;
    if (local(expected) || copy(expected)) return 4;
    if (second() || first()) return 5;
    return counts != 2 || masks != 2 || locals != 3 || copies != 3;
}
