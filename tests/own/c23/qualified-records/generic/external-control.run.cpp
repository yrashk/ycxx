// [expr.ref], [dcl.type.decltype]. No definition is required.
// EXIT: 0
union Port { int data; volatile int signal; };
typedef union Port Channel;
extern const Channel input;
extern const volatile union Port output;

static_assert(__is_same(decltype(&input.data), const int *));
static_assert(__is_same(decltype(&input.signal), const volatile int *));
static_assert(__is_same(decltype(&output.data), volatile const int *));

int main() { return 0; }
