// [basic.scope.block] and [expr.call]. Lookup finds the local object.
unsigned int make(int);
enum { Flag = 64 };
unsigned long wide()
{
    int make = 7;
    unsigned int word = Flag | make(1); //! error
    return word;
}
