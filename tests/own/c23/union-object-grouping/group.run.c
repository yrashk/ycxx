// N3096 6.7.10 and 6.9.2. A later definition selects the second member.
// EXIT: 0
union Slot { int x; int y; };
typedef union Slot Alias;
extern Alias item;
union Slot item;
Alias item = {.y = 13};
extern union Slot item;
int main(void) { return item.y != 13; }
