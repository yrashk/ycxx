// [basic.scope.scope]. Both declarations of the variable must agree on its type.
typedef struct Left { int x; int y; } Left;
struct Right { int x; int y; };
extern Left item;
struct Right item = {3, 7}; //! error
