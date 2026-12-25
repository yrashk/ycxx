// N3096 6.9.1p12. Only the path with an explicit pointer return supplies a value.
static int *select_cell(int *p, int found) {
    if (found) return p;
    *p = 17;
}

int main(void) {
    int cell = 0;
    select_cell(&cell, 0);
    if (cell != 17) return 1;
    return select_cell(&cell, 1) != &cell;
}
