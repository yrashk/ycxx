// N3096 6.4.4.2. Binary64 round on the native targets.
// EXIT: 0
struct Box { double a[2]; };
struct Box box;

int main(void)
{
    struct Box *p = &box;
    p->a[0] = 9007199254740993.;
    p->a[1] = 9007199254740995.;
    if (p->a[0] != 9007199254740993.) return 1;
    if (p->a[0] != 9007199254740992.) return 2;
    if (p->a[1] != 9007199254740995.) return 3;
    if (p->a[1] != 9007199254740996.) return 4;
    return 0;
}
