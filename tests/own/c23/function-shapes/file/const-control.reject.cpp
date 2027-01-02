// [expr.ass], [conv.func] and [expr.unary.op].
int ping(void);
extern int (*const locked)();
void bad(void)
{
    locked = ping;
}
//! error@6:12
