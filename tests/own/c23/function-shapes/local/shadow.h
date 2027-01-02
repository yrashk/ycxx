// N3096 6.2.1 and 6.7.10. [basic.scope.block], [dcl.init].
typedef int (*Poll)(void);
int outer(void) { return 13; }
int inner(void) { return 67; }
int main(void)
{
    Poll slot;
    slot = outer;
    {
        Poll slot;
        slot = &inner;
        if (slot() != 67) return 1;
    }
    return slot() != 13;
}
