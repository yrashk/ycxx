// PEER: provider.cpp
// EXIT: 50
// N3220 4p6 and 6.7.7.4p14. The attribute does not change external linkage.
extern int combine(int left, int right) __attribute__((const));
extern int combine(int, int);
int main(void) { return combine(19, 12); }
