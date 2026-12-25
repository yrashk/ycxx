// N3096 6.7.8. Both forms designate pointers to the same complete row type.
int main(void) {
    typedef int Row[2];
    typedef int (*Handle)[1 + 1];
    int a[2] = {3, 7};
    Row *r = &a;
    Handle h = r;
    if (sizeof *h != sizeof(Row) || h != r) return 1;
    (*h)[1] = 19;
    return (*r)[1] != 19;
}
