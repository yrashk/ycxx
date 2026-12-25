// N3220 6.8.3p2 and 6.8.5.3p5. A final label acts as if followed by a null statement.
static int check(int x) {
    int value = 0;
    switch (x) {
    case 1:
        value = 2;
    case 2:
    }
    switch (x) {
    case 2:
        value += 5;
    default:
    }
    return value;
}

int main(void) {
    if (check(1) != 2)
        return 1;
    if (check(2) != 5)
        return 2;
    if (check(3) != 0)
        return 3;
    return 0;
}
