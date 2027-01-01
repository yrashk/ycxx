// N3096 6.7.10 and 6.9.2. These are both initialized definitions.
// FLAGS: -pedantic-errors
union Slot { int x; int y; };
union Slot item = {11};
union Slot item = {13};
//! error@5:12
