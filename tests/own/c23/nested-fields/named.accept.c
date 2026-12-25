// N3220 6.7.3.2p11 and 6.7.3.4p5. Both members use the completed structure type.
struct Point { int x; int y; };
struct Line {
    struct Point start;
    struct Point end;
};
