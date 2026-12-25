// [dcl.typedef]. The two arrays have the same type and independent storage.
typedef int Row[2];
Row first = {1, 2}, second = {7};

int main() {
    if (second[1] != 0) return 1;
    second[1] = 9;
    return first[1] != 2 || second[1] != 9;
}
