// [dcl.link]/5 and [dcl.fct]. Array adjustment never changes the callback arity.
extern "C" int combine(int *, int);
extern "C" int bad()
{
    int (*op)(int a[2]) = combine; //! error
    return 0;
}
