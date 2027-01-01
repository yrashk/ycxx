// N3096 6.7.2.1 and 6.7.10.
// EXIT: 0
typedef struct Pair { int x; int y; } Pair;
Pair item = {11, 13};
int main(void) { return item.y != 13; }
