// N3220 6.7.7.2p1-2 and 6.7.9p3. Both names specify the same complete structure.
typedef struct Point { int x; int y; } Position;
typedef const Position *Location;
typedef const struct Point *Location;
int locate(Location);

// N3220 6.7.7.2p1 and 6.7.9p3. Only the first pointer is const.
typedef Position *const Fixed, *Movable;
typedef Position *const Fixed;
typedef Position *Movable;
