// N3096 6.3.2.3 and 6.7.10. [conv.ptr], [basic.stc.static].
typedef int (*Poll)(void);
int ready(void) { return 61; }
int step(void)
{
    static Poll slot = nullptr;
    static Poll other = 0;
    if (other) return 1;
    if (slot) return slot();
    slot = &ready;
    return 17;
}
int main(void)
{
    if (step() != 17) return 1;
    return step() != 61;
}
