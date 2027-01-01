// [expr.ref]. Member access through a pointer yields an lvalue.
// EXIT: 0
struct Box { int x; };
struct Box box;

struct Box *get(void)
{
    return &box;
}

int main(void)
{
    get()->x = 11;
    int *p = &get()->x;
    if (*p != 11) return 1;
    get()->x += 2;
    return box.x != 13;
}
