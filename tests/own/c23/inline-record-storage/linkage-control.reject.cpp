// [basic.link]. The first declaration of item gives it external linkage.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; };
extern Pair item;
static Pair item; //! error
