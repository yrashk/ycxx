// N3096 6.7.2.1, 6.7.2.3 and 6.7.10. Only the first member takes a positional initializer.
// FLAGS: -pedantic-errors
union Slot { int x; int y; } item = {11, 13};
//! error@3:42
