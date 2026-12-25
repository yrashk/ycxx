// N3096 5.1.2.2.3p1. Only the path reaching the closing brace returns zero.
// EXIT: 0
int main(void) {
    int value = 3;
    value = value + 4;
    if (value != 7)
        return 19;
}
