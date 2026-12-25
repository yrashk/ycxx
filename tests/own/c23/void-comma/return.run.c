// N3096 6.5.17p2. The final read sees both calls in source order.
static int count = 0;

static void tick(void) {
    ++count;
}

static void scale(void) {
    count *= 10;
}

static int next(void) {
    return tick(), scale(), tick(), count;
}

int main(void) {
    if (next() != 11) return 1;
    if (next() != 121) return 2;
    return count != 121;
}
