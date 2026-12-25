// N3096 6.7.10. Parenthesized commas sequence effects within a single initializer.
static int combine(int a, int b) {
    return 10 * a + b;
}

int main(void) {
    int x = 1;
    int y = 2;
    int data[] = {(x += 3, (x++, x * 2)), combine((y++, y), 7)};
    if (x != 5 || y != 3) return 1;
    return data[0] != 10 || data[1] != 37;
}
