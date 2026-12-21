// N3096 6.7 and 6.9.2. Initializers attach only to their own objects.
static int seed = 4, next(void), total, sum(int, int), limit = 11;

int main(void) {
    if (total != 0) return 1;
    total = sum(next(), limit);
    return total != 16 || seed != 5;
}

static int next(void) { return ++seed; }
static int sum(int a, int b) { return a + b; }
