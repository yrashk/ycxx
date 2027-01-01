// [dcl.enum] and [expr.call]. A shared base does not convert between these enums.
enum Span : short { Far = 99 };
enum Limit : short { Near = 7 };
int measure(Span);
int test()
{
    const Limit limit = Near;
    return measure(limit); //! error
}
