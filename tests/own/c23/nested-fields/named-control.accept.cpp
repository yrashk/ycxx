// [class.mem]. Both members have the complete class type Point.
struct Point { int x; int y; };
struct Line {
    struct Point start;
    struct Point end;
};
