// [class.union] and [basic.def].
// EXIT: 0
union Slot { int x; int y; };
extern union Slot item;
union Slot item = {11};
int main(void) { return item.x != 11; }
