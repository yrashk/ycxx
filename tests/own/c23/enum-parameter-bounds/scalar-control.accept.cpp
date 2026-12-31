// [dcl.array], [dcl.fct]. Constant bounds disappear from the function type.
enum { Rows = 2 };
enum Padding : unsigned short { Extra = 1 };
int scan(const int input[Rows]);
int scan(const int [Extra + 2]);
int scan(const int *);
static_assert(__is_same(decltype(&scan), int (*)(const int *)));
