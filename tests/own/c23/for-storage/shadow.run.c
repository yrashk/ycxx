// N3096 6.2.1 and 6.8.5.3. Each loop has a distinct static object.
static int check(int later) {
    int n = 17;
    int sum = 0;
    for (static int n = 1; n < 3; ++n) sum += n;
    if (n != 17) return 1;
    for (static int n = 5; n < 7; ++n) sum += n;
    if (n != 17) return 2;
    return sum != (later ? 0 : 14);
}

int main(void) {
    if (check(0)) return 1;
    return check(1);
}
