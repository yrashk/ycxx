// PEER: owner.cpp
// N3096 6.2.2. A later extern keeps the earlier internal linkage.
typedef int Row[2];
static Row shared = {3, 7};
extern Row shared;
Row public_row = {11, 13};
int *other(void);

int main(void) {
    int *p = other();
    if (p == shared || p[0] != 19 || p[1] != 11) return 1;
    shared[0] = 1;
    p[1] = 5;
    return p[0] != 19 || shared[1] != 7 || public_row[1] != 13;
}
