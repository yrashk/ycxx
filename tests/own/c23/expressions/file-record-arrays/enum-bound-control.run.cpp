// [dcl.array] and [dcl.init.aggr]. Use index order because C++ lacks array designators.
// EXIT: 0
struct P { int x; int y; };
enum Index { First = 0, Last = 1, Base = 17 };
struct P rows[Last + 1] = {{0, Base - Last}, {Base + Last}};

int main(void)
{
    if (sizeof rows != 16) return 1;
    if (rows[0].x != 0 || rows[0].y != 16) return 2;
    if (rows[1].x != 18 || rows[1].y != 0) return 3;
    return 0;
}
