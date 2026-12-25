// N3096 6.7.6.3. Supply the minimum number of elements, then one more.
static int sum(const int a[static 3]) {
    return a[0] + a[1] + a[2];
}

int main(void) {
    int exact[] = {3, 5, 7};
    int larger[] = {2, 3, 5, 11};
    if (sum(exact) != 15) return 1;
    return sum(larger) != 10;
}
