// N3096 6.5.1.1, 6.7.6.3p7 and 6.9.1 example 2. Compare adjusted prototypes.
void g(int cb(void));
static_assert(_Generic(&g, void (*)(int (*)(void)): 1, default: 0));
int apply(int (int), int);
static_assert(_Generic(&apply, int (*)(int (*)(int), int): 1, default: 0));
typedef int Fn(int);
int through(Fn f, int x);
static_assert(_Generic(&through, int (*)(int (*)(void), int): 0,
                       int (*)(int (*)(int), int): 1));
