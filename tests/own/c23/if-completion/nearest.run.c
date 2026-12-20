// N3096 6.8.4.1. The first else belongs to the inner if.
static int select_value(int outer, int inner) {
    if (outer)
        if (inner) return 3;
        else return 5;
    else return 7;
}

int main(void) {
    if (select_value(1, 1) != 3) return 1;
    if (select_value(1, 0) != 5) return 2;
    return select_value(0, 1) != 7;
}
