// N3096 6.4.4.2. Binary64 extremes on the native targets.
// EXIT: 0
struct Box { double a[2]; };
struct Box box;

int main(void)
{
    struct Box *p = &box;
    p->a[0] = 1e9999;
    p->a[1] = 1e-9999;
    if (p->a[0] != 1e9999) return 1;
    if (p->a[0] == 1.7976931348623157e308) return 2;
    if (p->a[1] != 1e-9999) return 3;
    if (p->a[1] != 0.) return 4;
    return 0;
}

// GCC warns at 9:5, 10:5, 11:5 and 13:5. Clang warns at 9:15, 10:15, 11:20 and 13:20.
