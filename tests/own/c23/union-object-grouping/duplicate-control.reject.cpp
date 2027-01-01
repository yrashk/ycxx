// [class.union] and [basic.def]. These are both initialized definitions.
// FLAGS: -pedantic-errors
union Slot { int x; int y; };
union Slot item = {11};
union Slot item = {13}; //! error
