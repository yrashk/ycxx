// [expr.unary.op]. Parentheses preserve the xvalue category of the cast.
struct Item {};
void bad(Item& item) {
    const Item *p = &(static_cast<const Item&&>(item)); //! error
}
