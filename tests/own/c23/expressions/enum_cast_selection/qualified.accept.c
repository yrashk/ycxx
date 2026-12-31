// N3220 6.3.2.1, 6.5.2.1 and 6.7.4.1. Qualification does not change these selections.
enum Track { left = -2, right = 3 };
static_assert(_Generic((const enum Track)3, enum Track: 1, default: 0));
static_assert(_Generic((enum Track volatile)-2, int: 1, default: 0));
static_assert(_Generic((const volatile enum Track)3, int: 1, default: 0));
