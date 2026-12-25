// N3096 6.3.2.3p3-4, 6.5.2.2, 6.5.9 and 6.7.10p12.
static int is_null(const int *value) {
    return value == ((void *)0);
}

int main(void) {
    const int *p = ((void *)0);
    if (((void *)0) != p)
        return 1;
    if (!is_null(p))
        return 2;
    if (!is_null(((void *)0)))
        return 3;
    return 0;
}
