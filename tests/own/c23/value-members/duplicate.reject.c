// N3220 6.2.3p1 and 6.7.1p4. The two fields share one member name space.
typedef struct { int x; int y; } Point;
struct Line {
    Point start;
    Point start; //! error:11
};
