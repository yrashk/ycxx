// N3096 6.7.2.3 and 6.9.2.
// EXIT: 0
extern struct Pair item;
struct Pair { int x; int y; };
struct Pair item = {11, 13};
int main(void) { return item.y != 13; }
