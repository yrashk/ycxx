// N3220 §§6.5.16, 6.8.5.3p3. Only the final colon ends each case label.
int select_value(int x) {
    switch (x) {
    case 1 ? 0 ? 2 : 3 : 4: return 13;
    case 0 ? 5 : 1 ? 6 : 7: return 16;
    default: return 0;
    }
}

int main(void) {
    if (select_value(3) != 13 || select_value(6) != 16) return 1;
    if (select_value(2) || select_value(4)) return 2;
    if (select_value(5) || select_value(7)) return 3;
    return 0;
}
