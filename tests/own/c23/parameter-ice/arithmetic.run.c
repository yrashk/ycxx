// N3096 6.7.6.2-3. The computed bound is checked before adjustment.
int sum(int a[1 + 2]) {
    return a[2];
}

int main(void) {
    int a[3] = {0, 1, 2};
    return sum(a) != 2;
}
