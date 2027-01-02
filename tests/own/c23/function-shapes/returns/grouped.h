// N3096 6.5.1, 6.5.2.2 and 6.7.10. [expr.prim.paren], [dcl.init].
typedef int (*Poll)(void);
int ready(void) { return 31; }
Poll choose(int enabled)
{
    if (enabled) return ready;
    return nullptr;
}

int main(void)
{
    Poll p = ((choose(1)));
    if (!p) return 1;
    return p() != 31;
}
