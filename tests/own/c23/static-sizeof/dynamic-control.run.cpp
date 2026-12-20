// [stmt.dcl]. C++ permits the first call to supply a runtime value.
static int inspect(int n) {
    static int saved = n;
    return saved;
}

int main() {
    if (inspect(7) != 7) return 1;
    return inspect(9) != 7;
}
