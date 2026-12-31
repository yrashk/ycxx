// [class.union] and [dcl.init.aggr]. Give each selected member first position.
union ByteFirst { unsigned char byte; int full; };
union IntFirst { int full; unsigned char byte; };
union Pair { int other; int left; };

int main()
{
    ByteFirst small = {static_cast<unsigned char>(-3)};
    IntFirst large = {1028};
    Pair equal = {39};
    if (small.byte != static_cast<unsigned char>(-3)) return 1;
    if (large.full != 1028) return 2;
    return equal.other != 39;
}
