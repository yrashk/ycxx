// [stmt.dcl]. Only the first call initializes the C++ pointer from the parameter.
static int first = 7;
static int second = 11;

static int read(int *input) {
    static int *saved = input;
    return *saved;
}

int main() {
    if (read(&first) != 7) return 1;
    first = 13;
    return read(&second) != 13;
}
