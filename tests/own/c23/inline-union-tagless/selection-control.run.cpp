// [class.union] and [dcl.init.aggr]. Select the second member by assignment.
// EXIT: 0
union Slot { int x; int y; } item = {11};
int main()
{
    item.y = 13;
    return item.y != 13;
}
