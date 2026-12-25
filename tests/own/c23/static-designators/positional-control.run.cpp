// [dcl.init.aggr]. Check positional initialization and static persistence.
static int row[] = {0, 42, 0};

static int step() {
    static int slots[3] = {3, 5};
    if (slots[2]) return -1;
    return slots[1]++;
}

int main() {
    if (sizeof row != 3 * sizeof(int) || row[1] != 42) return 1;
    if (step() != 5) return 2;
    return step() != 6;
}
