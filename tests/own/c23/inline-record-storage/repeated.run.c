// N3096 6.2.2 and 6.9.2. Two tentative definitions precede an initialized definition.
// EXIT: 0
struct Pair { int x; int y; } item;
struct Pair item;
struct Pair item = {11, 13};
int main(void) { return item.y != 13; }
