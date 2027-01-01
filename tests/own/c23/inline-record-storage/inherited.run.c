// N3096 6.2.2 and 6.9.2. The extern declaration inherits internal linkage.
// EXIT: 0
static struct Pair { int x; int y; } item;
extern struct Pair item;
int main(void) { return item.y; }
