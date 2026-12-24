// N3220 6.7.3.2 and 6.7.9. The largest field and the strictest alignment come from different members.
struct Point { int x; int y; int z; };
typedef struct Point Coordinate;
typedef Coordinate Position;
union Slot {
    volatile Position location;
    unsigned long word;
    const Coordinate origin;
};
