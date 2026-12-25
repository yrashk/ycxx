// N3096 6.3.2.1 and 6.5.6. Each step selects one complete row.
int a[2][2] = {{2, 3}, {5, 7}};
int (*p)[2] = a;

int main(void) {
    if (p != a || sizeof *p != 2 * sizeof(int)) return 1;
    p = p + 1;
    (*p)[0] += 6;
    return a[1][0] != 11 || p[0][1] != 7 || a[0][0] != 2;
}
