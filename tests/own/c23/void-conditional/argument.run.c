// N3096 6.5.2.2 and 6.5.17. The comma in the first argument supplies its value.
static int pack(int a, int b) {
    return 10 * a + b;
}

int main(void) {
    int n = 1;
    int result = pack(((n ? (void)++n : (void)--n), n), 7);
    return n != 2 || result != 27;
}
