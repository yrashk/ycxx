// [expr.ref] and [expr.call].
// EXIT: 0
struct Pad { int a; int b; int c; int d; };
struct Wide { struct Pad pad; int x; };
int calls;

struct Wide make(int n)
{
    struct Wide value = { { 2, 3, 5, 7 }, 11 };
    value.x = n;
    calls = calls + 1;
    return value;
}

int main(void)
{
    if (make(37).x != 37) return 1;
    if (calls != 1) return 2;
    if (make(-9).pad.a != 2) return 3;
    if (calls != 2) return 4;
    return make(13).x - 13;
}
