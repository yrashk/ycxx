// N3096 6.2.2 and 6.9.2. Only the object declaration carries extern.
// EXIT: 0
extern struct Pair { int x; int y; } item;
struct Pair item = {11, 13};
int main(void) { return item.y != 13; }
