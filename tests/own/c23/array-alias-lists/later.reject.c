// N3096 6.2.1. The last declarator is not yet visible.
typedef int Row[sizeof(Item)], Item; //! error:24
