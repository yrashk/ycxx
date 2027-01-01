// N3096 6.7.2.1 and 6.7.10.
// EXIT: 0
struct Pair { int x; int y; } item = {.y = 13};
int main(void) { return item.y != 13; }
