// [dcl.typedef] and [dcl.init.aggr]. Name the unnamed class with a typedef before defining its object.
// EXIT: 0
typedef struct { int x; int y; } Pair;
Pair item = {11, 13};

int main()
{
    return item.y != 13;
}
