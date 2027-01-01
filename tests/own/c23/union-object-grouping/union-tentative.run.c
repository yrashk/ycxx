// N3096 6.7.10 and 6.9.2.
// EXIT: 0
union Slot { int x; int y; };
union Slot item;
int main(void) { return item.x; }
