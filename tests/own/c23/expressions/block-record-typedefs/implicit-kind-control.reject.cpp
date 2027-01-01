// [dcl.type.elab]. The first declaration already introduced a union in this block.
int bad(void)
{
    typedef union State Choice;
    struct State { int code; }; //! error
    return 0;
}
