// N3096 6.2.4, 6.6 and 6.7.10. [basic.stc.static], [basic.start.static].
typedef int (*Poll)(void);
int first(void) { return 19; }
int second(void) { return 47; }

int step(void)
{
    static Poll slot = first;
    int value = slot();
    slot = &second;
    return value;
}

int independent(void)
{
    static Poll slot = &first;
    return slot();
}

int main(void)
{
    if (step() != 19) return 1;
    if (step() != 47) return 2;
    return independent() != 19;
}
