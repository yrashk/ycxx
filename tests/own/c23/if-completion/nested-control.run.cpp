// [stmt.if], [stmt.return]. Each branch returns the selected value.
static int choose(int x) {
    if (x < 0) return -1;
    else if (x == 0) return 0;
    else return 1;
}

int main() {
    return choose(-1) != -1 || choose(0) != 0 || choose(2) != 1;
}
