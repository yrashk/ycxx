// N3096 6.7.10 and 6.9.2.
// EXIT: 0
typedef union Slot { int x; int y; } Alias;
extern Alias item;
Alias item;
int main(void) { return item.x; }
