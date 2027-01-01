// [basic.link] and [dcl.init.aggr]. Only the object has internal linkage.
// EXIT: 0
struct Pair { int x; int y; };
static Pair item = {11, 13};

int main()
{
    return item.y != 13;
}
