// [dcl.fct] and [expr.call]. Combine the alias declaration and the direct definition.
// EXIT: 0
typedef int (*Action)(int);
Action pick(void);
int twice(int n) { return n + n; }
int (*pick(void))(int) { return twice; }

int main()
{
    int n = 7;
    int value = pick()(n++);
    if (n != 8) return 1;
    return value != 14;
}
