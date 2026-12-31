// N3220 6.5.3.4 and 6.7.4.1. Combine aggregate and member qualification at the pointee.
enum Mode { first = -1, last = 6 };
struct Entry { char prefix[13]; enum Mode mode; const enum Mode frozen; volatile enum Mode live; };
static_assert(_Generic(&((struct Entry *)0)->mode, int *: 1, default: 0));
static_assert(_Generic(&((const struct Entry *)0)->mode, const enum Mode *: 1, default: 0));
static_assert(_Generic(&((const struct Entry *)0)->live, const volatile enum Mode *: 1, default: 0));
static_assert(_Generic(&((volatile struct Entry *)0)->frozen, const volatile enum Mode *: 1, default: 0));
static_assert(_Generic(&((struct Entry *)0)->frozen, enum Mode *: 0, default: 1));
static_assert(_Generic(*&((struct Entry *)0)->mode + 1, int: 1, default: 0));
static_assert(_Generic((&((struct Entry *)0)->mode)[0] + 1, int: 1, default: 0));
static_assert(_Generic(1 ? *&((struct Entry *)0)->mode : 0, int: 1, default: 0));
