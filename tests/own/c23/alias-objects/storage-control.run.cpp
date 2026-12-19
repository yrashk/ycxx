// [dcl.typedef], [dcl.init.aggr]. The arrays have distinct automatic storage.
typedef int Row[3];

int main() {
    Row first = {17}, second = {25};
    const Row fixed = {42};
    second[2] = first[0] + second[0];
    if (sizeof first != sizeof(Row) || first[2] != 0) return 1;
    return second[2] != fixed[0] || fixed[1] != 0;
}
