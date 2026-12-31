// [dcl.typedef]. Reusing a name requires the same type.
int conflict()
{
    struct First { int key; };
    struct Second { int key; };
    typedef First Alias;
    typedef Second Alias; //! error
    return 0;
}
