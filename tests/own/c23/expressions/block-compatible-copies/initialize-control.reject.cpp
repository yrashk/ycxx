// [class.pre] and [dcl.init]. Shadowing declares a distinct class.
int bad()
{
    struct Pair { int x; int y; };
    Pair source = {3, 5};
    {
        struct Pair { int x; int y; };
        Pair local = source; //! error
    }
    return 0;
}
