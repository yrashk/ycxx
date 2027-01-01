// [class.union] and [dcl.init.aggr]. Put the desired member first in each C++ definition.
union Small { unsigned char byte; int full; };
union Large { int full; unsigned char byte; };
union Pair { int right; int left; };

Small narrowed = {static_cast<unsigned char>(-3)};
Large widened = {4099};
Pair second = {61};

int main()
{
    if (narrowed.byte != static_cast<unsigned char>(-3)) return 1;
    if (widened.full != 4099) return 2;
    return second.right != 61;
}
