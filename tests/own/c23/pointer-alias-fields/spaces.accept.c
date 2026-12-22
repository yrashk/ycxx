// N3220 6.2.3p1. A member with the typedef's spelling leaves the ordinary name visible.
typedef int *Cursor;
struct Range {
    Cursor Cursor;
    Cursor end;
};
