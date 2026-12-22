// N3220 6.2.3p1. The first member does not hide the ordinary typedef name.
typedef struct { long position; } Offset;
struct Index {
    int Offset;
    Offset start;
};
