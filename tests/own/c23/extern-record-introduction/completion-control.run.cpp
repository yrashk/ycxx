// [dcl.type.elab] and [basic.def].
// EXIT: 0
extern struct Pair item;
struct Pair { int x; int y; };
struct Pair item = {11, 13};
int main(void) { return item.y != 13; }
