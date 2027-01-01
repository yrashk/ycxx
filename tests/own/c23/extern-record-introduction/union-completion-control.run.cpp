// [dcl.type.elab] and [basic.def].
// EXIT: 0
extern union Slot item;
union Slot { int x; int y; };
union Slot item = {11};
int main(void) { return item.x != 11; }
