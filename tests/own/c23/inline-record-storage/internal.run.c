// N3096 6.2.2 and 6.9.2.
// EXIT: 0
static struct Pair { int x; int y; } item = {11, 13};
int main(void) { return item.y != 13; }
