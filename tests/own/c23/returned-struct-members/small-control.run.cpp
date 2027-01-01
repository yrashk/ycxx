// [expr.ref] and [expr.call].
// EXIT: 0
struct Pair { int x; int y; };
struct Pair f(void);
int calls;

int main(void)
{
    if (f().x != -17) return 1;
    if (calls != 1) return 2;
    int last = f().y;
    if (last != 23) return 3;
    return calls != 2;
}

struct Pair f(void)
{
    struct Pair result = { -17, 23 };
    calls = calls + 1;
    return result;
}
