// N3096 6.8.1 and 6.8.4.2. The default label may follow an initialized declaration.
static int select_value(int key) {
    switch (key) {
    case 1:
        int value = 7;
        return value;
    default:
        return 3;
    }
}

int main(void) {
    if (select_value(1) != 7) return 1;
    return select_value(0) != 3;
}
