// [dcl.fct], [dcl.type.decltype] and [basic.def.odr]. Neither address requires a definition.
// EXIT: 0
void notify(int poll(void));
int apply(int f(int), int);
static_assert(__is_same(decltype(&notify), void (*)(int (*)(void))));
static_assert(__is_same(decltype(&apply), int (*)(int (*)(int), int)));
int main() { return 0; }
