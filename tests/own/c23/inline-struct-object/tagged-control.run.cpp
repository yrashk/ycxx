// [class.pre] and [dcl.init.aggr].
// EXIT: 0
struct Pair { int x; int y; } item = {11, 13};
int main(void) { return item.y != 13; }
