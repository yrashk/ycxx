// N3220 6.3.2.1, 6.5.3.3 and 6.5.7. Both ranks occupy eight bytes on our targets.
static void copy_long(unsigned long *out, const long *in) {
    *out = *in;
}

static void copy_long_long(unsigned long long *out, const long long *in) {
    *out = *in;
}

int main(void) {
    const long a[] = {1, -4294967297L};
    const long long b[] = {2, -8589934593LL};
    unsigned long c[2] = {3};
    unsigned long long d[2] = {4};
    if (sizeof a != 16 || sizeof b != 16 || sizeof c != 16 || sizeof d != 16)
        return 1;
    copy_long(c + 1, a + 1);
    copy_long_long(d + 1, b + 1);
    if (c[1] != 0xfffffffeffffffffUL || d[1] != 0xfffffffdffffffffULL)
        return 2;
    if (c[0] != 3 || d[0] != 4)
        return 3;
    return 0;
}
