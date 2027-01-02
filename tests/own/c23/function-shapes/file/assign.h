// N3096 6.9.2, 6.5.16.1 and 6.5.2.2. [basic.start.static], [expr.call].
int (*slot)();
int sample(void) { return 53; }
int main(void)
{
    slot = sample;
    return slot() != 53;
}
