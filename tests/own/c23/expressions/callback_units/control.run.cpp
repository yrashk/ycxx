// [dcl.fct], [dcl.link] and [expr.call]. Keep one C++ definition of the class.
// EXIT: 0
extern "C" {
typedef int (*Step)(int);
struct Table {
    int bias;
    int (*step)(const int n);
    int tail;
};

int twice(int n) { return 2 * n; }
int adjust(int n) { return n - 19; }

int apply(const Table *p, int n) {
    Step fn = p->step;
    return fn(n) + p->bias - p->tail;
}

void replace(Table *p) {
    p->step = adjust;
}
}

int main() {
    Table table{13, twice, 5};
    if (apply(&table, 17) != 42) return 1;
    replace(&table);
    if (table.step != adjust || table.bias != 13 || table.tail != 5) return 2;
    if (table.step(7) != -12) return 3;
    return apply(&table, -3) != -14;
}
