// N3096 6.7.2.3 and 6.9.2.
// EXIT: 0
extern union Slot item;
union Slot { int x; int y; };
union Slot item = {11};
int main(void) { return item.x != 11; }
