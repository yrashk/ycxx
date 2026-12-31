// [class.pre] and [class.copy.assign]. The classes do not share an assignment operator.
int bad()
{
    struct Pair { int x; int y; };
    Pair source = {3, 5};
    {
        struct Pair { int x; int y; };
        Pair local = {7, 11};
        source = local; //! error
    }
    return 0;
}
