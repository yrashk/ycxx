// N3096 6.2.7. A typedef spelling cannot merge two distinct tags.
struct Left { int x; int y; };
typedef struct Right { int x; int y; } Right;
extern struct Left item;
Right item = {3, 7};
//! error@5:7
