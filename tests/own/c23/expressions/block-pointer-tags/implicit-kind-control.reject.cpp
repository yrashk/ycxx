// [dcl.type.elab]. The first declaration already introduced a union in this block.
int bad(void)
{
    union State volatile *p = 0;
    struct State *q = 0; //! error
    return 0;
}
