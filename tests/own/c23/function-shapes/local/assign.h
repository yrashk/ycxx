// N3096 6.3.2.1, 6.5.16.1 and 6.7.6.3. [conv.func], [expr.call].
int ping(void) { return 37; }
int main(void)
{
    int (*slot)();
    slot = ping;
    return slot() != 37;
}
