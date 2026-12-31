// N3096 6.2.7, 6.7.2.1 and 6.7.6.3. Define Table independently in each C unit.
// PEER: provider.run.c
// EXIT: 0
struct Table {
    int bias;
    int (*step)(const int n);
    int tail;
};

int apply(const struct Table *, int);
void replace(struct Table *);
int adjust(int);

static int twice(int n) {
    return 2 * n;
}

int main(void) {
    struct Table table = {13, twice, 5};
    if (apply(&table, 17) != 42) return 1;
    replace(&table);
    if (table.step != adjust || table.bias != 13 || table.tail != 5) return 2;
    if (table.step(7) != -12) return 3;
    return apply(&table, -3) != -14;
}
