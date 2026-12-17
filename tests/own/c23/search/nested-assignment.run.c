// N3220 6.5.17.1p3, 6.5.3.2p2 and 6.8.6.2.
static int collect(const int *p, int n) {
    int i = 0;
    int total = 0;
    int last = 0;
    while (i < n) {
        total = total + (last = i[p]);
        i = i + 1;
    }
    return total + last;
}

int main(void) {
    int a[] = {4, 9, 6};
    if (collect(a, 3) != 25)
        return 1;
    return 0;
}
