// N3096 6.2.4 and 6.7.10. [basic.start.static], [dcl.init].
typedef int (*Poll)(void);
int ready(void) { return 31; }
int step(void)
{
    static Poll slot;
    if (slot) return slot();
    slot = ready;
    return 7;
}
int main(void)
{
    if (step() != 7) return 1;
    return step() != 31;
}
