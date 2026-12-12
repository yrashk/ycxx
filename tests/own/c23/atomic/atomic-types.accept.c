_Atomic(unsigned long) by_specifier;
_Atomic unsigned long by_qualifier;
const volatile _Atomic unsigned long qualified;

static_assert(_Generic(&by_specifier, _Atomic unsigned long *: 1, default: 0));
static_assert(_Generic(&by_qualifier, _Atomic(unsigned long) *: 1, default: 0));
static_assert(_Generic(&by_specifier, unsigned long *: 0, default: 1));
static_assert(_Generic(&qualified, const volatile _Atomic(unsigned long) *: 1, default: 0));
static_assert(_Generic(qualified, unsigned long: 1, default: 0));
static_assert(_Generic((typeof(qualified) *)0, const volatile _Atomic unsigned long *: 1, default: 0));
static_assert(_Generic((typeof_unqual(qualified) *)0, unsigned long *: 1, default: 0));
