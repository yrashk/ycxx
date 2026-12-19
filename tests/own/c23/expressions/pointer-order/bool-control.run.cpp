// [expr.rel] C++ compares composite pointer types and yields bool.
int kind(bool) { return 1; }
int kind(int) { return 2; }

int main() {
    int data[2];
    int *first = data;
    const int *second = data + 1;
    void *erased = first;
    if (kind(first < second) != 1) return 1;
    if (kind(erased <= second) != 1) return 2;
    if (!(first < second) || !(second > erased)) return 3;
    return 0;
}
