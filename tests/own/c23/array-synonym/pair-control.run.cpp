// [dcl.typedef]. Both names denote the full array.
typedef int Row[2];
typedef Row Pair;
typedef Row Pair;
int main() {
    Pair a = {3, 5};
    return sizeof a != 2 * sizeof(int) || a[1] != 5;
}
