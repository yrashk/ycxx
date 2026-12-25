// N3220 6.2.1 and 6.7.1. A local may hide the enumerator only once in this scope.
enum { Limit = 5 };
int check(void)
{
    unsigned int first = Limit, Limit = 9, Limit = 11; //! error:44
    return first == Limit;
}
