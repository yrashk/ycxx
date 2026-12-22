// [dcl.typedef] and [dcl.ptr]. The typedef and class name designate the same type.
typedef struct Point { int x; int y; } Position;
typedef const Position *Location;
typedef const struct Point *Location;
int locate(Location);
