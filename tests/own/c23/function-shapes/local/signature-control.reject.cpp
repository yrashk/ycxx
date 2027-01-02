// [expr.ass], [conv.func] and [expr.unary.op].
typedef int (*Poll)(void);
int sample(int);
void bad(void)
{
    Poll slot;
    slot = sample;
}
//! error@7:12
