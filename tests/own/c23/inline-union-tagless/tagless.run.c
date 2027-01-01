// N3096 6.7.2.1, 6.7.2.3 and 6.7.10.
// EXIT: 0
struct { int x; int y; } item = {11, 13};
int main(void) { return item.y != 13; }
