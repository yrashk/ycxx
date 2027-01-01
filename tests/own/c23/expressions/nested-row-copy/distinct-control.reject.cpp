// [dcl.init.aggr]. The source has a distinct class type.
struct Pair { int x; int y; };
struct Other { int x; int y; };

int bad()
{
    Other source = {11, 13};
    Pair rows[2] = {source, 17, 19}; //! error
    return rows[0].x;
}
