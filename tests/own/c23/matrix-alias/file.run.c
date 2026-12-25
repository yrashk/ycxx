// N3096 6.7.8 and 6.7.10. The typedef supplies both matrix dimensions.
typedef int Grid[2][2];
Grid a = {{1}, {2}};

int main(void) {
    if (a[0][1] || a[1][1]) return 1;
    a[0][1] = a[0][0] + a[1][0];
    return a[0][1] != 3 || a[1][0] != 2;
}
