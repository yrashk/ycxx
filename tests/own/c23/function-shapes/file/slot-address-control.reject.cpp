// [expr.ass], [conv.func] and [expr.unary.op].
int (*slot)();
int (*other)(void);
void bad(void)
{
    slot = &other;
}
//! error@6:12
