// [dcl.type.elab] and [class.pre]. The forward declaration establishes a non-union class.
// FLAGS: -pedantic-errors
struct Pair;
extern Pair item;
union Pair { int x; int y; }; //! error
