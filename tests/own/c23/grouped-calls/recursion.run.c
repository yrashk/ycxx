// N3096 6.5.2.2. The defining declaration is visible in the function body.
static int sum_to(int n) {
    if (n == 0) return 0;
    return n + ((sum_to))(n - 1);
}

int main(void) {
    return (sum_to)(5) != 15;
}
