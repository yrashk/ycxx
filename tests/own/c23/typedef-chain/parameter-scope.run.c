// N3220 6.2.1p4,7. The parameter hides the typedef only inside its own scope.
typedef int Number;
typedef Number Index;

int next(int Index);
Index next(int Index) {
    return Index + 1;
}

int main(void) {
    if (next(11) != 12)
        return 1;
    return 0;
}
