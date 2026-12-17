// N3096 6.3.2.3p3, 6.5.9 and 6.5.16.1. Replacing the copy leaves the parameter unchanged.
static int check(int *source) {
    int *p = 0;
    if (nullptr != p)
        return 1;
    p = source;
    if (p == nullptr)
        return 2;
    p = ((void *)0);
    if (p != 0)
        return 3;
    p = source;
    p = nullptr;
    if (0 != p)
        return 4;
    p = source;
    p = 0x0UL;
    if (p != nullptr)
        return 5;
    if (source == 0)
        return 6;
    return 0;
}

int main(void) {
    int values[] = {17};
    return check(values);
}
