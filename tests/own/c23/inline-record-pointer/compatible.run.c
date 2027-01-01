// N3096 6.7.6.1 and 6.9.2.
// EXIT: 0
struct Pair { int x; int y; } *item;
extern struct Pair *item;
int main(void) { return item != 0; }
