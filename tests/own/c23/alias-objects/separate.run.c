// N3096 6.3.2.1 and 6.7.8. Each declarator creates a separate array.
typedef int Row[3];

static void fill(int *p) {
    p[0] = 17;
    p[1] = 25;
    p[2] = -1;
}

int main(void) {
    Row first, second = {7}, third = {};
    fill(first);
    if (sizeof first != sizeof(Row) || first[2] != -1) return 1;
    if (second[0] != 7 || second[1] || second[2]) return 2;
    if (third[0] || third[1] || third[2]) return 3;
    second[1] = first[0] + first[1];
    return second[1] != 42 || first[1] != 25 || third[1] != 0;
}
