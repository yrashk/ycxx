// [stmt.switch], [expr.const] A const integral variable can supply the label.
int choose(int value) {
    const int offset = 5;
    switch (value) {
    case 3 + offset: return 1;
    default: return 0;
    }
}

int main() {
    return choose(8) != 1 || choose(5) != 0;
}
