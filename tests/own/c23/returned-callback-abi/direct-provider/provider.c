// N3096 6.7.6.3 and 6.9.1. The definition spells out both parameter lists.
int increase(int n) { return n + 3; }
int decrease(int n) { return n - 3; }

int (*choose(int index))(int value)
{
    if (index) return increase;
    return decrease;
}
