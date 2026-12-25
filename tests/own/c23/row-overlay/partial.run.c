// N3096 6.7.10. An unbraced scalar replaces only the first row element.
int main(void) {
    int a[2][2] = {[0] = {1, 2}, [0] = 3};
    if (a[0][0] != 3 || a[0][1] != 2) return 1;
    return a[1][0] || a[1][1];
}
