// N3096 6.5.15 and 6.7.3. The common type retains the array qualification.
static int pick(int left) {
    const int a[2] = {3, 5};
    const int b[2] = {7, 11};
    const void *selected = left ? &a : &b;
    if (left && selected != &a) return 1;
    if (!left && selected != &b) return 2;
    return (*(left ? &a : &b))[1] != (left ? 5 : 11);
}

int main(void) {
    return pick(0) || pick(1);
}
