// [class.pre] and [class.copy.assign]. The classes have different identities.
int bad(int n)
{
    struct { int x; } a = {n};
    struct { int x; } b = {7};
    b = a; //! error
    return b.x;
}
