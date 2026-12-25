// [over.ics.rank] and [conv.array]. Distinct overloads despite equal widths.
static int rank(const long *) { return 1; }
static int rank(const long long *) { return 2; }

int main() {
    long a[] = {0};
    long long b[] = {0};
    return rank(a) != 1 || rank(b) != 2;
}
