// [dcl.decl] and [dcl.array].
// EXIT: 0
struct Pair { int x; int y; } items[2] = {{11, 13}, {17, 19}};
int main(void) { return items[1].y != 19; }
