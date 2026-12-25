// N3096 6.8.4.2. Only fallthrough executes the initializer.
static int select_value(int key) {
    int effects = 0;
    switch (key) {
    case 0:
        int value = ++effects;
        effects += value;
    case 1:
        value = 5;
        return 10 * effects + value;
    }
    return -1;
}

int main(void) {
    if (select_value(0) != 25) return 1;
    return select_value(1) != 5;
}
