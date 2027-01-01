// [expr.ref], [expr.ass] and [expr.unary.op]. Each use calls get exactly once.
// EXIT: 0
struct Box { int x; };
struct Box box;
int calls;

struct Box *get(void)
{
    calls = calls + 1;
    return &box;
}

int main(void)
{
    box.x = 11;
    get()->x += 2;
    if (calls != 1) return 1;
    if (box.x != 13) return 2;
    int value = get()->x;
    if (calls != 2) return 3;
    if (value != 13) return 4;
    int *address = &get()->x;
    if (calls != 3) return 5;
    if (address != &box.x) return 6;
    *address = 19;
    return box.x != 19;
}
