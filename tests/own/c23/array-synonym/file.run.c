// N3096 6.7 and 6.7.8. Repeating the name with the same type is permitted.
typedef int Row[2];
typedef Row Pair;
typedef Row Pair;
typedef Pair Values;
Values a = {1, 2};

int main(void) {
    if (sizeof(Pair) != 2 * sizeof(int)) return 1;
    return a[0] != 1 || a[1] != 2;
}
