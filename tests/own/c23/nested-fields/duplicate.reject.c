// N3220 6.2.3p1 and 6.7.1p4. Both fields declare the same name in one structure.
struct Point { int x; int y; };
struct Line {
    struct Point start;
    struct Point start; //! error:18
};
