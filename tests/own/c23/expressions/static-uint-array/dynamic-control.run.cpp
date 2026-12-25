// [stmt.dcl] A C++ local static can capture the first argument.
unsigned int lookup(unsigned int input, int index) {
    static const unsigned int table[3] = {7, input,};
    return table[index];
}

int main() {
    if (lookup(19, 0) != 7) return 1;
    if (lookup(23, 1) != 19) return 2;
    if (lookup(29, 2) != 0) return 3;
    return 0;
}
