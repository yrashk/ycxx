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
    struct Box *p = get();
    p->x = 11;
    int *address = &p->x;
    if (*address != 11) return 1;
    p->x += 2;
    return box.x != 13;
}
