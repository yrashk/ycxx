// [dcl.ptr] and [basic.start.static].
// EXIT: 0
struct Pair { int x; int y; } *item;
extern struct Pair *item;
int main(void) { return item != 0; }
