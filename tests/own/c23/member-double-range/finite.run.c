// N3096 6.4.4.2. Binary64 finite on the native targets.
// EXIT: 0
struct Box { double a[2]; };
struct Box box;

int main(void)
{
    struct Box *p = &box;
    p->a[0] = 1.7976931348623157e308;
    p->a[1] = 5e-324;
    if (p->a[0] != 1.797693134862315708145274237317e308) return 1;
    if (p->a[0] == 1.7976931348623155e308) return 2;
    if (p->a[1] != 4.9406564584124654e-324) return 3;
    if (p->a[1] == 0.) return 4;
    return 0;
}
