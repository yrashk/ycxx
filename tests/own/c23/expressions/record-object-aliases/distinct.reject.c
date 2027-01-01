// N3096 6.2.7. The two tags denote distinct types despite equal layouts.
typedef struct Left { int x; int y; } Left;
struct Right { int x; int y; };
extern Left item;
struct Right item = {3, 7};
//! error@5:14
